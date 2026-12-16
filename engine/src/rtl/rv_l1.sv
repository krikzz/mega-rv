module rv_system #(
	parameter integer HZ = 66666666
)(
`ifdef OPL2
	input  wire fm_clk,
`endif
	output wire [159:0]trace,
	output wire uart_write,
	input  wire uart_ready,
	input  wire clk, reset,
`ifdef PSRAM_PAGE
	input  wire page0, page1,
`endif
	output wire [21:0]rom_addr,
	input  wire [15:0]rom_data,
	output wire fetch,
	output wire [17:0]sa,
	inout  wire [15:0]sd,
	output wire sce, soe, slb, sub_n,
	output reg swe,
	output wire mclk, lrck, sdin,
	output wire [21:0]pa,
	inout  wire [15:0]pd,
	output wire pce, poe, plb, pub_n,
	output reg pwe,
	input  wire video_busy, video_drawing,
	output wire submit, palette_wr,
	output wire [7:0]palette_idx,
	input  wire [31:0]fifo_status,
	input  wire [7:0]fifo_byte,
	output wire cpu_push, cpu_pop,
	input  wire [31:0]pad,
	output wire [31:0]color,
	output wire color_wr

);

	// The chosen core has one outstanding refill per port, four or sixteen words per line
	// and permanently asserted response ready on both ports.
	wire iv, dv, rv, wv, wl, store;
	wire [31:0]ia, da, ra, wa, wd;
	wire [3:0]mask;
	wire [1:0]size;
`ifdef MEGA_L1_16
	localparam integer B = 2; // 4 x 32 bits
`else
	localparam integer B = 4; // 16 x 32 bits
`endif
	reg [4:0]phase;
	reg [B - 1:0]beat;
	reg [20:0]index;
	reg [31:0]insn, data;
	reg rom_rsp, rom_load, ierr, drsp, derr, rrsp, rerr, wrsp, werr;
	reg refill, wb, final_write;
	wire [15:0]halfword = {rom_data[7:0], rom_data[15:8]};

	// PSRAM: address first, CE at +1, WE at +2, sample/end WE
	// at +R. Writes release CE at R+1 and address at H.
	localparam integer R = 10, H = R + 2, P = 4;
`ifndef PSRAM_PAGE
	wire page0 = 0, page1 = 0;
`endif
	reg [4:0]cycle;
	reg [20:0]word_addr;
	reg slow, narrow;
	reg [31:0]wdata;
	reg [3:0]lanes;
	reg writing;

	// 0x11 and 0x12 are non-cacheable DMA aliases for SRAM and PSR1.
	wire ram			= da[31:19] == 13'h220;
	wire psram			= da[31:23] == 9'h024;
	wire frame_reg		= da == 32'h1000000c;
	wire timer_reg		= da == 32'h10000020 && !store;
	wire lut			= da[31:10] == 22'h40001 && store;
	assign palette_idx	= da[9:2];

	wire accept;

	assign submit		= accept && frame_reg && store;
	assign palette_wr	= accept && lut;

	wire sound_req;
	wire rom = ra[31:23] == 9'h100;
	reg sram_rd, sram_wr, upper, write_tail;
	wire fetching	= phase != 0;
	wire idle		= !reset && !sram_wr && cycle == 0 && !(rom_load && fetching);
	wire wf			= wa[31:19] == 13'h1020;
	wire ws			= wa[31:23] == 9'h104;
	wire rf			= ra[31:19] == 13'h1020;
	wire rs			= ra[31:23] == 9'h104;
	reg read_tail;
	wire wok			= idle && !(wf && (sound_req || read_tail)) && !(ws && video_drawing);
	wire rok			= idle && !wv && !(rf && sound_req) && !(rs && video_drawing) && (!rom || !fetching);
	wire write_start	= wv && wok;
	wire read_start		= rv && rok;
	wire ready			= !reset && !fetching && !(read_start && rom);
	wire uart			= da == 32'h1000001c && store;
	assign uart_write	= accept && uart;

	wire dready = idle && !wv && !rv && (!uart || uart_ready) &&
		!(frame_reg && video_busy) && !((psram || lut) && video_drawing) &&
		!(ram && (sound_req || (store && read_tail)));

	assign accept = dv && dready;

	// Thirds of a clock allow 66 2/3 MHz as well as 80 and 85 MHz.
	localparam integer US_PERIOD = (3 * HZ + 500000) / 1000000;
	reg [7:0]us_phase;
	reg [31:0]timer_us;

	always @(posedge clk)
	begin
		if(reset)
		begin
			us_phase	<= 0;
			timer_us	<= 0;
		end
			else
		if(us_phase >= US_PERIOD - 3)
		begin
			us_phase	<= us_phase - (US_PERIOD - 3);
			timer_us	<= timer_us + 1'b1;
		end
			else
		begin
			us_phase	<= us_phase + 8'd3;
		end
	end

	reg rom_ce, rom_high;

	assign fetch	= rom_ce;
	assign rom_addr	= {index, rom_high};

	wire mapped		= da == 32'h10000000 && (!store || mask == 4'hf);
	assign color_wr	= accept && store && mapped;

	wire fifo_io	= da == 32'h10000004 && (!store || mask == 4'hf);
	wire fifo_stat	= da == 32'h10000008 && !store;
	assign cpu_push	= accept && fifo_io && store;
	assign cpu_pop	= accept && fifo_io && !store;

	// A subword request visits only its addressed half, including byte stores.
	// Reads capture on the response edge. Writes retain setup, WE and hold.
	// Include FPGA output, board and input delays in the SRAM read window.
`ifdef VIDEO_PIPE
	// Extra settling clock on both halves of a CPU refill.
	localparam integer SR = 4;
`else
	localparam integer SR = 2;
`endif
	localparam integer SW	= 4; // setup, two clocks of WE, hold
	wire last_cycle			= cycle == (slow ? (writing ? 2 * H : H + R) : (writing ? 2 * SW : 2 * SR))
		|| (narrow && cycle == (slow ? (writing ? H : R) : (writing ? SW : SR)));
	reg high_half, selected;
	wire [1:0]enables = high_half ? lanes[3:2] : lanes[1:0];
	wire [17:0]sound_addr;
	wire [3:0]playing;
	wire sound_reg = da[31:4] == 28'h1000001;

	// Keep the binary cycle decoder out of the SRAM pin paths. In particular
	// 011 -> 100 must not grant PCM or switch halves while WE is rising.
	wire sound_grant = sound_req && !sram_rd && !sram_wr && !write_tail && !reset;
`ifdef OPL2
	wire [9:0]queued;
	wire [31:0]sound_status = {6'b0, queued, 12'b0, playing};

	fm_audio #(

		.HZ(HZ)
	) mixer(

		.fm_clk(fm_clk),
		.queued(queued),
		.clk(clk),
		.reset(reset),
		.wr(accept && store && sound_reg),
`else
	wire [31:0]sound_status = {28'd0, playing};

	audio #(

		.HZ(HZ)
	) mixer(

		.clk(clk),
		.reset(reset),
		.wr(accept && store && sound_reg),
`endif
		.reg_no(da[3:2]),
		.value(color),
		.playing(playing),
		.request(sound_req),
		.grant(sound_grant),
		.address(sound_addr),
		.data(sd),
		.mclk(mclk),
		.lrck(lrck),
		.sdin(sdin)
	);

	assign sa			= sound_grant ? sound_addr : {word_addr[16:0], upper};
	assign soe			= !(sram_rd || sound_grant);
	assign sce			= soe && !sram_wr;
	assign {sub_n, slb}	= sram_wr ? ~(upper ? lanes[3:2] : lanes[1:0]) : {2 {soe}};
	assign sd			= sram_wr ? (upper ? wdata[31:16] : wdata[15:0]) : 16'bz;

	// The setup edge latches word_addr, lanes and wdata below. Launch a
	// complete two-clock pulse even if a synchronous reset intervenes.
	reg [1:0]pulse = 0;

	initial
		swe = 1;

	always @(posedge clk)
	begin
		read_tail	<= !soe;
		write_tail	<= sram_wr;
		swe			<= !pulse[0];
		pulse		<= pulse >> 1;

		if(reset)
		begin
			sram_rd	<= 0;
			sram_wr	<= |pulse || !swe;
		end
			else
		if(cycle == 0 && sram_wr)
		begin
			sram_wr <= |pulse || !swe;
		end
			else
		if(write_start || read_start || accept)
		begin
			sram_rd	<= (read_start && rf) || (accept && ram && !store);
			sram_wr	<= (write_start && wf) || (accept && ram && store);
			upper	<= accept && da[1];

			if((write_start && wf) || (accept && ram && store && (da[1] ? |mask[3:2] : |mask[1:0])))
				pulse <= 2'b11;
		end
			else
		if(last_cycle)
		begin
			sram_wr	<= 0;
			sram_rd	<= sram_rd && refill && !(&word_addr[B - 1:0]);
			upper	<= 0;
		end
			else
		if(sram_wr && cycle == SW)
		begin
			upper <= 1;

			if(|lanes[3:2])
				pulse <= 2'b11;
		end
			else
		if(sram_rd && cycle == SR)
			upper <= 1;
	end

	assign pa			= {word_addr, high_half};
	assign pce			= !selected;
	assign poe			= pce || writing;
	assign {pub_n, plb}	= pce ? 2'b11 : writing ? ~enables : 2'b00;
	assign pd			= !pce && writing ? (high_half ? wdata[31:16] : wdata[15:0]) : 16'bz;

	// Non-page reads insert an address hold clock at each CE boundary.
	wire ps_sample	= slow && !writing && (cycle == R || cycle == H + R);
	wire ps_pause	= ps_sample && selected && !page1;

	always @(posedge clk)
	begin
		if(reset)
		begin
			cycle		<= 0;
			high_half	<= 0;
			selected	<= 0;
			pwe			<= 1;
			drsp		<= 0;
			rrsp		<= 0;
			wrsp		<= 0;
			beat		<= 0;
		end
			else
		begin
			drsp	<= 0;
			rrsp	<= 0;
			wrsp	<= 0;
			pwe		<= !(selected && writing && ((cycle >= 2 && cycle < R) || (cycle > H + 1 && cycle < H + R)) && |enables);

			if(slow && (cycle == 1 || cycle == H + 1))
				selected <= 1;

			if((slow && writing && (cycle == R + 1 || cycle == H + R + 1))
				|| (ps_sample && (!page1 || (last_cycle && !(refill && !(&word_addr[B - 1:0]))))))
				selected <= 0;

			if(write_start || (read_start && !rom))
			begin
				wb			<= write_start;
				final_write	<= wl;
				refill		<= !write_start;
				slow		<= write_start ? ws : rs;
				narrow		<= 0;
				writing		<= write_start;
				high_half	<= 0;
				lanes		<= 4'hf;
				word_addr	<= write_start ? {wa[22:B + 2], beat} : {ra[22:B + 2], {B {1'b0}}};
				wdata		<= wd;
				cycle		<= 1;

				// Unmapped lines (including writes to PSR0) must never
				// select physical memory. Return a complete error burst.
				if(write_start)
				begin
					beat	<= wl ? 0 : beat + 1'b1;
					werr	<= !(ws || wf);

					if(!(ws || wf))
					begin
						cycle	<= 0;
						wrsp	<= wl;
					end
				end
					else
					rerr <= !(rs || rf);
			end
				else
			if(accept)
			begin
				wb		<= 0;
				refill	<= 0;
				derr	<= !(mapped || ram || psram || fifo_io || fifo_stat || frame_reg || lut || sound_reg || timer_reg);

				if(ram || psram)
				begin
					cycle		<= da[1] ? (psram ? H + 1 : (store ? SW + 1 : SR + 1)) : 1;
					narrow		<= size != 2;
					slow		<= psram;
					high_half	<= da[1];
					word_addr	<= da[22:2];
					lanes		<= mask;
					wdata		<= color;
					writing		<= store;

					// Acknowledge a buffered store immediately. cycle keeps
					// all later data and I/O requests ordered until WE ends.
					drsp <= store;
				end
					else
				begin
					drsp	<= 1;
					data	<= timer_reg ? timer_us : sound_reg ? sound_status :
						fifo_io ? {24'd0, fifo_byte} : fifo_stat ? fifo_status : pad;
				end
			end
				else
			if(cycle != 0)
			begin
				if(!writing && (!slow || selected))
				begin
					if(cycle == (slow ? R : SR))
						data[15:0] <= slow ? pd : sd;

					if(cycle == (slow ? H + R : 2 * SR))
						data[31:16] <= slow ? pd : sd;
				end

				if(ps_pause)
					cycle <= cycle;
				else
				if(last_cycle)
				begin
					drsp	<= !refill && !writing;
					rrsp	<= refill;
					wrsp	<= wb && final_write;
					cycle	<= 0;

					if(refill && !(&word_addr[B - 1:0]))
					begin
						high_half			<= 0;
						word_addr[B - 1:0]	<= word_addr[B - 1:0] + 1'b1;
						cycle				<= slow && page1 ? R - P + 1 : 1;
					end
				end
					else
				if(!writing && cycle == (slow ? R : SR))
				begin
					high_half	<= 1;
					cycle		<= slow ? (page1 ? H + R - P + 1 : H + 1) : SR + 1;
				end
					else
				begin
					if(slow && writing && cycle == H)
						high_half <= 1;
					cycle <= cycle + 1'b1;
				end
			end
		end
	end

	// PSR0 arbitrates I and D refills. I can overlap SRAM or PSR1.
	always @(posedge clk)
	begin
		if(reset)
		begin
			phase		<= 0;
			rom_load	<= 0;
			rom_rsp		<= 0;
			rom_ce		<= 0;
			rom_high	<= 0;
		end
			else
		begin
			rom_rsp <= 0;

			if((read_start && rom) || (iv && ready))
			begin
				rom_load	<= read_start && rom;
				index		<= {read_start && rom ? ra[22:B + 2] : ia[22:B + 2], {B {1'b0}}};
				ierr		<= ia[31:23] != 9'h100;
				phase		<= 1;
				rom_high	<= 0;
			end
				else
			if(fetching)
			begin
				if(phase == 1 || phase == R + 1)
					rom_ce <= 1;
				phase <= phase + 1'b1;

				if(phase == R)
				begin
					if(rom_ce)
						insn[15:0] <= halfword;

					if(!page0 && rom_ce)
					begin
						phase	<= R;
						rom_ce	<= 0;
					end
						else
					begin
						rom_high <= 1;

						if(page0)
							phase <= 2 * R - P + 1;
					end
				end

				if(phase == 2 * R)
				begin
					if(rom_ce)
						insn[31:16] <= halfword;

					if(!page0 && rom_ce)
					begin
						phase	<= 2 * R;
						rom_ce	<= 0;
					end
						else
					begin
						rom_rsp <= 1;

						if(&index[B - 1:0])
						begin
							phase	<= 0;
							rom_ce	<= 0;
						end
							else
						begin
							rom_high		<= 0;
							index[B - 1:0]	<= index[B - 1:0] + 1'b1;
							phase			<= page0 ? R - P + 1 : 1;
						end
					end
				end
			end
		end
	end

	assign trace = {32'd0, 9'h100, index, 2'b00, insn, 9'd0, word_addr, 2'd0,
		18'd0, phase[4], cycle[4], phase[3:0], cycle[3:0], {{(4 - B) {1'b0}}, beat}};

	VexiiRiscv core(

		.clk(clk),
		.reset(reset),
		.PrivilegedPlugin_logic_rdtime(64'd0),
		.PrivilegedPlugin_logic_harts_0_int_m_timer(1'b0),
		.PrivilegedPlugin_logic_harts_0_int_m_software(1'b0),
		.PrivilegedPlugin_logic_harts_0_int_m_external(1'b0),
		.FetchL1Plugin_logic_bus_cmd_valid(iv),
		.FetchL1Plugin_logic_bus_cmd_ready(ready),
		.FetchL1Plugin_logic_bus_cmd_payload_address(ia),
		.FetchL1Plugin_logic_bus_rsp_valid(rom_rsp && !rom_load),
		.FetchL1Plugin_logic_bus_rsp_payload_error(ierr),
		.FetchL1Plugin_logic_bus_rsp_payload_data(insn),
		.LsuL1Plugin_logic_bus_read_cmd_valid(rv),
		.LsuL1Plugin_logic_bus_read_cmd_ready(rok),
		.LsuL1Plugin_logic_bus_read_cmd_payload_address(ra),
		.LsuL1Plugin_logic_bus_read_rsp_valid(rrsp || (rom_rsp && rom_load)),
		.LsuL1Plugin_logic_bus_read_rsp_payload_error(rrsp && rerr),
		.LsuL1Plugin_logic_bus_read_rsp_payload_data(rrsp ? data : insn),
		.LsuL1Plugin_logic_bus_write_cmd_valid(wv),
		.LsuL1Plugin_logic_bus_write_cmd_ready(wok),
		.LsuL1Plugin_logic_bus_write_cmd_payload_fragment_address(wa),
		.LsuL1Plugin_logic_bus_write_cmd_payload_fragment_data(wd),
		.LsuL1Plugin_logic_bus_write_cmd_payload_last(wl),
		.LsuL1Plugin_logic_bus_write_rsp_valid(wrsp),
		.LsuL1Plugin_logic_bus_write_rsp_payload_error(werr),
		.LsuPlugin_logic_bus_cmd_valid(dv),
		.LsuPlugin_logic_bus_cmd_ready(dready),
		.LsuPlugin_logic_bus_cmd_payload_write(store),
		.LsuPlugin_logic_bus_cmd_payload_address(da),
		.LsuPlugin_logic_bus_cmd_payload_data(color),
		.LsuPlugin_logic_bus_cmd_payload_mask(mask),
		.LsuPlugin_logic_bus_cmd_payload_size(size),
		.LsuPlugin_logic_bus_cmd_payload_io(),
		.LsuPlugin_logic_bus_cmd_payload_fromHart(),
		.LsuPlugin_logic_bus_cmd_payload_uopId(),
		.LsuPlugin_logic_bus_rsp_valid(drsp),
		.LsuPlugin_logic_bus_rsp_payload_error(derr),
		.LsuPlugin_logic_bus_rsp_payload_data(data)
	);

endmodule
