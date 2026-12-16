// 36 by 24 tiles, four 72-pixel palette regions per line.
// Each pair of lines uses 4 x 15 opaque colors. CRAM transfers alternate
// banks 2/3 and 0/1; each transfer starts at bank slot 1 and skips slot 16.
module video(
`ifdef OPL2
	output wire [17:0]brm_addr,
	inout  wire [15:0]brm_data,
	output wire brm_oe_n, brm_we_n, brm_byte_n,
`endif
	input  wire clk, reset, submit, palette_wr,
`ifdef VIDEO_PIPE
	input  wire page_ok,
`endif
	input  wire [7:0]palette_idx,
	input  wire [31:0]value,
	output wire [21:0]address,
	input  wire [15:0]pixels,
	input  wire [15:0]md_offset,
	input  wire ack,
	output wire busy,
	output reg pending,
	output wire ce_n,
	output wire [15:0]md_data

);

	reg [17:0]lut[0:255];
`ifndef OPL2
	reg [15:0]tiles0[0:8191], tiles1[0:4095], tiles2[0:2047];
	reg [15:0]q0, q1, q2;
	reg [1:0]bank;
`endif
`ifdef MEGA_L1
	// Separate power-of-two banks keep the 12K palette in 12 M9Ks.
	reg [8:0]pal0[0:8191], pal1[0:4095];
`else
	reg [8:0]palettes[0:12287];
`endif
	reg [8:0]colors[0:14];
	reg [3:0]used, phase;
`ifdef VIDEO_PIPE
	localparam integer SETUP = 1, START_READ = 2, STREAM = 3, DRAIN = 4;
`elsif FAST80
	localparam integer LAST = 15;
	// End each pixel read to allow PSRAM refresh (tCEM).
	assign ce_n = phase <= 1 || phase == LAST;
`else
	localparam integer LAST	= 14;
	assign ce_n				= 0;
`endif
	reg [6:0]pair_no, x;
	reg [1:0]region;
	reg row, front;
	reg [22:0]base;
	wire [8:0]col = region * 9'd72 + x;

	// The V=14 scan updates banks 2/3 one row before the visible area.
	// Their first pair wraps from the bottom row to row zero.
	wire [7:0]scan_row	= {pair_no, row};
	wire [7:0]line_no	= !region[1] ? scan_row :
		scan_row == 0 ? 8'd191 : scan_row - 8'd1;

	// Center crop only. Keep the engine's original 320-byte row stride.
`ifdef VIDEO_PIPE
	// Prepare the next run while PSRAM streams the current one. The
	// palette and tile counters below still advance only on consume.
	reg [9:0]run_no;
	wire [7:0]read_row	= {run_no[9:3], run_no[0]};
	wire [7:0]read_line	= !run_no[2] ? read_row :
		read_row == 0 ? 8'd191 : read_row - 8'd1;

	reg [21:0]first;
	wire advance_run;

	always @(posedge clk)
	begin
		if(reset || submit)
			run_no <= 0;
		else
		if(advance_run)
			run_no <= run_no + 1'b1;
		first <= base[22:1] + 22'd648 + read_line * 22'd160 + run_no[2:1] * 22'd36;
	end

	wire incoming;
	wire [7:0]incoming_idx;

	video_reader reader(

		.clk(clk),
		.reset(reset),
		.start(phase == START_READ),
		.first(first),
		.advance_run(advance_run),
		.last_run(run_no == 767),
		.page_ok(page_ok),
		.pixels(pixels),
		.address(address),
		.ce_n(ce_n),
		.valid(incoming),
		.idx(incoming_idx)
	);

	// Two 72x2 blocks share one M9K. While the reader fills one bank,
	// sample both ends and the interior of the other before encoding.
	// 32 probes + 144*2 clocks fit inside the 330-clock PSRAM stream.
	reg [8:0]blocks[0:511];
	reg bank_in;
	reg [7:0]pos_in;
	reg [8:0]step;
	wire probe		= step < 32;
	wire sending	= step < 320;

	// Sample pairs at roughly equal spacing, outside-in and interleaved.
	wire [3:0]group_no = {1'b0, step[2], step[3], step[4]} ^
		{4 {step[1]}};

	wire [7:0]offset	= group_no * 8'd9 + {5'd0, group_no[3:1]};
	wire [7:0]pos_out	= probe ? {offset[7:1], step[0]} : step[8:1] - 8'd16;
	reg [8:0]block_q;
	reg valid_idx, probe_idx, probe_lut, probe_rgb, parity_lut, parity_rgb;
	wire [7:0]pixel_idx = block_q[7:0];

	always @(posedge clk)
	begin
		if(incoming)
			blocks[{bank_in, pos_in}] <= {pos_in[0] ^ (pos_in >= 72), incoming_idx};
		block_q		<= blocks[{~bank_in, pos_out}];
		valid_idx	<= !reset && sending && (probe || !step[0]);
		probe_idx	<= probe;
		probe_lut	<= probe_idx;
		probe_rgb	<= probe_lut;
		parity_lut	<= block_q[8];
		parity_rgb	<= parity_lut;

		if(reset || submit)
		begin
			bank_in	<= 0;
			pos_in	<= 0;
			step	<= 320;
		end
			else
		begin
			if(sending)
				step <= step + 1'b1;

			if(incoming)
			begin
				if(pos_in == 143)
				begin
					pos_in	<= 0;
					bank_in	<= !bank_in;
					step	<= 0;
				end
					else
					pos_in <= pos_in + 1'b1;
			end
		end
	end
`else
	reg [22:0]byte_addr;

	always @(posedge clk)
		byte_addr <= base + 23'd1296 + line_no * 23'd320 + col;

	assign address = byte_addr[22:1];
`endif
	wire [13:0]tile_addr = (line_no[7:3] * 14'd36 + col[8:3]) * 14'd16 +
		{line_no[2:0], col[2]};

	wire [13:0]pal_addr = (front ? 14'd0 : 14'd6144) +
		{pair_no, ~region[1], region[0], used};

	assign busy = phase != 0 || pending;

	// DMA source addresses in the MCV macros are biased by one word.
	wire [14:0]rd		= md_offset[15:1] - 1'b1;
	wire [13:0]pal_rd	= rd[13:0] - 14'h100 + (front ? 14'd6144 : 14'd0);
	wire [13:0]tile_rd	= rd[13:0] - 14'h1900;
`ifdef OPL2
	wire [15:0]tile_q = brm_data;
`else
	wire [15:0]tile_q = !bank[1] ? q0 : bank[0] ? q2 : q1;
`endif
`ifdef MEGA_L1
	reg [8:0]pal_q0, pal_q1;
	reg pal_bank;
	wire [8:0]pal_q = pal_bank ? pal_q1 : pal_q0;
`else
	reg [8:0]pal_q;
`endif
	reg select_pal;

	always @(posedge clk)
	begin
`ifdef MEGA_L1
		pal_q0		<= pal0[pal_rd[12:0]];
		pal_q1		<= pal1[pal_rd[11:0]];
		pal_bank	<= pal_rd[13];
`else
		pal_q <= palettes[pal_rd];
`endif
`ifndef OPL2
		bank	<= tile_rd[13:12];
		q0		<= tiles0[tile_rd[12:0]];
		q1		<= tiles1[tile_rd[11:0]];
		q2		<= tiles2[tile_rd[10:0]];
`endif
		select_pal <= rd < 15'h1900;

		if(palette_wr)
			lut[palette_idx] <= value[17:0];
	end

	assign md_data = select_pal ? {4'b0, pal_q[8:6], 1'b0, pal_q[5:3], 1'b0, pal_q[2:0], 1'b0} : tile_q;

	function automatic [4:0]diff(input  [2:0]a, b);
		diff = a > b ? a - b : b - a;
	endfunction

	reg [17:0]sample_rgb;
`ifdef VIDEO_PIPE
	wire [8:0]rgb = (parity_rgb ^ region[1]) ? sample_rgb[17:9] : sample_rgb[8:0];
`else
	wire [8:0]rgb = (x[0] ^ line_no[0]) ? sample_rgb[17:9] : sample_rgb[8:0];
`endif
	reg [4:0]distance[0:14];
	reg [8:0]best[0:15];
	reg [11:0]packed_pixels;
	integer i;
`ifdef VIDEO_PIPE
	// An exact hit is enough to decide whether to append a color. Update
	// immediately so the following pixel sees it, even within a word.
	reg valid_rgb, valid_lut;
	reg [17:0]lut_q;
	wire [14:0]hits;
	genvar k;

	generate
		for(k = 0; k < 15; k = k + 1)
		begin : exact
			assign hits[k] = k < used && rgb == colors[k];
		end
	endgenerate

	wire add		= !(|hits) && used < 15;
	wire consume	= valid_rgb && !probe_rgb;
	reg [4:0]valid_pipe;
	reg [3:0]new_code[0:4];
	reg [13:0]addr_pipe[0:4];
	reg [4:0]write_pipe, final_pipe;
	wire [3:0]code			= new_code[4] != 0 ? new_code[4] : best[1][3:0];
	wire emit				= valid_pipe[4];
	wire tile_write			= write_pipe[4];
	wire [13:0]write_addr	= addr_pipe[4];
`ifdef OPL2
	// One word per four pixels, at least eight 85 MHz clocks apart.
	// Keep WE low for four clocks between setup and hold cycles.
	reg [17:0]dst;
	reg [15:0]tile_word;
	reg [6:0]store = 0;
	reg draining, writing, drive;
	wire tile_put = emit && tile_write && !reset;

	always @(posedge clk)
	begin
		store	<= {store[5:0], tile_put};
		drive	<= tile_put || |store[4:0];
		writing	<= |store[3:0];

		if(tile_put)
		begin
			dst			<= 18'h3c800 + write_addr;
			tile_word	<= {packed_pixels, code};
		end

		if(reset || store[6])
			draining <= 0;

		if(!reset && emit && final_pipe[4])
			draining <= 1;
	end

	assign brm_addr		= drive ? dst : 18'h3c800 + tile_rd;
	assign brm_data		= drive ? tile_word : 16'bz;
	assign brm_we_n		= !writing;
	assign brm_oe_n		= !pending;
	assign brm_byte_n	= !pending && !drive;
`endif
	// The local color table is updated immediately. The DMA palette
	// RAM can accept the same update one cycle later, before drain ends.
	reg pal_store;
	reg [13:0]pal_dest;
	reg [8:0]pal_color;

	always @(posedge clk)
	begin
		pal_store	<= !reset && valid_rgb && add;
		pal_dest	<= pal_addr;
		pal_color	<= rgb;

		if(pal_store)
		begin
			if(pal_dest[13])
				pal1[pal_dest[11:0]] <= pal_color;
			else
				pal0[pal_dest[12:0]] <= pal_color;
		end
	end

	// Match the distance register and four levels of the minimum tree.
	always @(posedge clk)
	begin
		valid_lut		<= !reset && valid_idx;
		valid_rgb		<= !reset && valid_lut;
		valid_pipe		<= reset ? 0 : {valid_pipe[3:0], consume};
		write_pipe		<= {write_pipe[3:0], x[1:0] == 3};
		final_pipe		<= {final_pipe[3:0], x == 71 && row && region == 3 && pair_no == 95};
		new_code[0]		<= add ? used + 1'b1 : 0;
		addr_pipe[0]	<= tile_addr;

		for(integer j = 1; j < 5; j = j + 1)
		begin
			new_code[j]		<= new_code[j - 1];
			addr_pipe[j]	<= addr_pipe[j - 1];
		end
	end
`else
	wire [7:0]pixel_idx		= byte_addr[0] ? pixels[15:8] : pixels[7:0];
	wire add				= best[1][8:4] != 0 && used < 15;
	wire [3:0]code			= add ? used + 1'b1 : best[1][3:0];
	wire consume			= phase == LAST;
	wire emit				= consume;
	wire tile_write			= x[1:0] == 3;
	wire [13:0]write_addr	= tile_addr;
`endif
	always @(posedge clk)
	begin
`ifdef VIDEO_PIPE
		lut_q		<= lut[pixel_idx];
		sample_rgb	<= lut_q;
`else
		sample_rgb <= lut[pixel_idx];
`endif
		for(i = 0; i < 15; i = i + 1)
			distance[i] <= i < used ? diff(rgb[8:6], colors[i][8:6]) +
				diff(rgb[5:3], colors[i][5:3]) + diff(rgb[2:0], colors[i][2:0]) : 5'd31;

		for(i = 0; i < 7; i = i + 1)
			best[8 + i] <= distance[2 * i] <= distance[2 * i + 1] ?
				{distance[2 * i], 4'(2 * i + 1)} : {distance[2 * i + 1], 4'(2 * i + 2)};
		best[15] <= {distance[14], 4'd15};

		for(i = 1; i < 8; i = i + 1)
			best[i] <= best[2 * i] <= best[2 * i + 1] ? best[2 * i] : best[2 * i + 1];

		if(!reset && emit)
		begin
			packed_pixels <= {packed_pixels[7:0], code};
`ifndef OPL2
			if(tile_write)
			begin
				if(!write_addr[13])
					tiles0[write_addr[12:0]] <= {packed_pixels, code};
				else
				if(!write_addr[12])
					tiles1[write_addr[11:0]] <= {packed_pixels, code};
				else
					tiles2[write_addr[10:0]] <= {packed_pixels, code};
			end
`endif
		end

		if(reset)
		begin
			phase	<= 0;
			pending	<= 0;
			front	<= 0;
		end
			else
		if(pending && ack)
		begin
			pending	<= 0;
			front	<= !front;
		end
			else
		if(submit && !busy)
		begin
			base	<= value[22:0];
			phase	<= 1;
			pair_no	<= 0;
			region	<= 0;
			row		<= 0;
			x		<= 0;
			used	<= 0;
`ifdef VIDEO_PIPE
`ifdef OPL2
		end
			else
		if(draining && store[6])
		begin
`else
		end
			else
		if(emit && final_pipe[4])
		begin
`endif
			phase	<= 0;
			pending	<= 1;
`endif
`ifdef VIDEO_PIPE
		end
			else
		if(valid_rgb && probe_rgb)
		begin
			if(add)
			begin
				colors[used]	<= rgb;
				used			<= used + 1'b1;
			end
`endif
		end
			else
		if(consume)
		begin
			if(add)
			begin
				colors[used] <= rgb;
`ifndef VIDEO_PIPE
`ifdef MEGA_L1
				if(pal_addr[13])
					pal1[pal_addr[11:0]] <= rgb;
				else
					pal0[pal_addr[12:0]] <= rgb;
`else
				palettes[pal_addr] <= rgb;
`endif
`endif
				used <= used + 1'b1;
			end
`ifndef VIDEO_PIPE
			phase <= 1;
`endif
			x <= x + 1'b1;

			if(x == 71)
			begin
`ifndef VIDEO_PIPE
				phase <= 1;
`endif
				x	<= 0;
				row	<= !row;

				if(row)
				begin
					used	<= 0;
					region	<= region + 1'b1;

					if(region == 3)
					begin
						pair_no <= pair_no + 1'b1;

						if(pair_no == 95)
						begin
`ifdef VIDEO_PIPE
							phase <= DRAIN;
`else
							phase	<= 0;
							pending	<= 1;
`endif
						end
					end
				end
			end
		end
`ifdef VIDEO_PIPE
			else
		if(phase == SETUP || phase == START_READ)
			phase <= phase + 1'b1;
`else
		else
		if(phase != 0)
			phase <= phase + 1'b1;
`endif
	end

endmodule
