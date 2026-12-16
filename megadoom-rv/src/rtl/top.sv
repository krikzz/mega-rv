module top(

	inout  [15:0]MD_D,
	input  [23:1]MD_A,
	input  MD_ASn,
	input  MD_CASn,
	input  MD_CEHn,
	input  MD_CELn,
	input  MD_OEn,
	input  MD_WEHn,
	input  MD_WELn,
	input  MD_VCLK,
	input  MD_ECLK,
	input  MD_SRSTFn,
	output MD_CART,
	output MD_DTAKn,
	output MD_HRSTFn,
	output [3:0]MD_SMS,

	output MD_DDIR,
	output MD_DOEn,

	output MKEY_ACT,
	output MKEY_SET,

	output [21:0]PSR0_A,
	inout  [15:0]PSR0_D,
	output PSR0_OEn,
	output PSR0_WEn,
	output PSR0_LBn,
	output PSR0_UBn,
	output PSR0_CEn,

	output [21:0]PSR1_A,
	inout  [15:0]PSR1_D,
	output PSR1_OEn,
	output PSR1_WEn,
	output PSR1_LBn,
	output PSR1_UBn,
	output PSR1_CEn,

	output [17:0]SRM_A,
	inout  [15:0]SRM_D,
	output SRM_OEn,
	output SRM_WEn,
	output SRM_LBn,
	output SRM_UBn,
	output SRM_CEn,

	output [17:0]BRM_A,
	inout  [15:0]BRM_D,
	output BRM_OEn,
	output BRM_WEn,
	output BRM_LBn,
	output BRM_UBn,

	inout  [9:0]FCI_IO,
	input  FCI_MOSI,
	input  FCI_SCK,
	output FCI_MISO,

	//input  DCLK,//shorted with FCI_SCK

	input  FPG_GPCK,
	inout  [4:0]FPG_GPIO,

	input  CLK,
	input  BTN,
	output LED_G,
	output LED_R,

	output DAC_MCLK,
	output DAC_LRCK,
	output DAC_SCLK,
	output DAC_SDIN

);

	// Pin interface and menu handshake based on krikzz mega-ed-pub fpga_pro/SE.
	assign FCI_IO[0]	= 1;
	assign FCI_IO[4]	= 1;

	wire cfg_reset;

	// Suppress requests during initial mapper setup. Once the game runs,
	// edlink can still request the menu with the RV and console in reset.
	reg launched			= 0;
	reg [21:0]menu_timer	= 0;
	assign FCI_IO[6]		= BTN || menu_timer != 0;
	assign MD_SMS			= 4'bz;
	assign MD_CART			= 0;
	assign MD_DTAKn			= 1'bz;
	assign MKEY_ACT			= 1;
	assign MKEY_SET			= 0;
	assign LED_G			= 1'bz;
	assign LED_R			= 1'bz;
	assign DAC_SCLK			= 1'b1;
`ifndef OPL2
	assign BRM_A								= 18'd0;
	assign BRM_D								= 16'bz;
	assign {BRM_OEn, BRM_WEn, BRM_LBn, BRM_UBn}	= 4'b1111;
`else
	assign BRM_UBn = BRM_LBn;
`endif

`ifdef FAST85
	localparam integer MULT = 17, DIV = 10;
`elsif FAST80
	localparam integer MULT = 8, DIV = 5;
`else
	localparam integer MULT = 4, DIV = 3;
`endif
	localparam integer HZ = 50000000 * MULT / DIV;
`ifdef ALTERA_RESERVED_QIS
	wire [4:0]pll_clocks;
	wire locked;

	altpll #(

		.inclk0_input_frequency(20000),
		.clk0_multiply_by(MULT),
		.clk1_multiply_by(17),
		.clk1_divide_by(40),
		.port_clk1("PORT_USED"),
		.clk0_divide_by(DIV),
		.operation_mode("NORMAL"),
		.intended_device_family("Cyclone IV E"),
		.compensate_clock("CLK0"),
		.port_locked("PORT_USED"),
		.width_clock(5)
	) pll(

		.inclk({1'b0, CLK}),
		.clk(pll_clocks),
		.locked(locked),
		.areset(1'b0)
	);

	wire sysclk = pll_clocks[0];
`else
	wire sysclk = CLK, locked = 1'b1;
`endif
	reg [23:0]hold_reset	= 0;
	reg [2:0]button			= 0;

	always @(posedge sysclk)
	begin
		button <= {button[1:0], BTN};

		if(!locked || button[2:1] == 2'b01)
			hold_reset <= 0;
		else
		if(hold_reset != 1)
			hold_reset <= hold_reset - 1'b1;
	end

	assign MD_HRSTFn = hold_reset != 1 ? 1'b0 : 1'bz;

	reg [2:0]srst = 0;

	always @(posedge sysclk)
		srst <= {srst[1:0], MD_SRSTFn};

	wire reset = !srst[2] || hold_reset != 1;

	wire [23:0]addr	= {MD_A, 1'b0};
	wire write		= !MD_CELn && !MD_ASn && !MD_WEHn && !MD_WELn;
	reg [2:0]wr_sync;
	reg [15:0]data_q;
	reg [23:0]addr_q;

	always @(posedge sysclk)
	begin
		wr_sync <= reset ? 3'd0 : {wr_sync[1:0], write};

		if(write)
		begin
			data_q	<= MD_D;
			addr_q	<= addr;
		end
	end

	wire run;
	wire [31:0]rv_data, rv_read;
	wire rv_wr;

	// A full-word "QUIT" write to the RV mailbox requests the same
	// 30 ms MCU menu restart as edlink. Normal colors use only 12 bits.
	wire game_quit = run && rv_wr && rv_data == 32'h51554954;

	always @(posedge sysclk)
	begin
		if(run)
			launched <= 1;

		if((cfg_reset && launched) || game_quit)
			menu_timer <= HZ / 100 * 3;
		else
		if(menu_timer != 0)
			menu_timer <= menu_timer - 1'b1;
	end

	wire [15:0]md_read;

	md_mailbox boxes(

		.clk(sysclk),
		.reset(reset),
		.md_wr(wr_sync[2:1] == 2'b01),
		.md_addr(addr_q),
		.md_data(data_q),
		.md_read(md_read),
		.rv_run(run),
		.rv_wr(rv_wr && !game_quit),
		.rv_data(rv_data),
		.rv_read(rv_read)
	);

	wire [21:0]fetch_address;
	wire [31:0]fifo_status;
	wire [7:0]fifo_byte;
	wire cpu_push, cpu_pop;
	wire [95:0]pi_debug;

	ed_spi ed(

		.debug(pi_debug),
		.cfg_reset(cfg_reset),
		.clk(sysclk),
		.reset(!run),
		.mosi(FCI_MOSI),
		.ss(FCI_IO[1]),
		.spi_clk(FCI_SCK),
		.miso(FCI_MISO),
		.empty(FCI_IO[2]),
		.cpu_push(cpu_push),
		.cpu_pop(cpu_pop),
		.cpu_byte(rv_data[7:0]),
		.rx_byte(fifo_byte),
		.status(fifo_status)
	);

	wire fetch;

	assign MD_DDIR	= !MD_CELn && !MD_OEn;
	assign MD_DOEn	= 0;

	wire [21:0]cpu_addr, video_addr;
	wire pce, poe, busy, submit, palette_wr, pending;
	wire [7:0]palette_idx;
	wire [15:0]video_data;
`ifdef VIDEO_PIPE
	// Keep the video phase decoder off the page address and CE paths.
	// Only switch owners with both PSRAM clients idle.
	reg drawing = 0;

	always @(posedge sysclk)
	begin
		if(!run || pending)
			drawing <= 0;
		else
		if(submit)
			drawing <= 1;
	end
`else
	wire drawing = busy && !pending;
`endif
	wire video_ce_n, mem_we_n;
`ifdef PSRAM_PAGE
	// ISSI Rev D3 figures 6/7. Both chips perform R,R,W(0),W(F0)
	// followed by R,R,W(0),R(CR) before releasing the CPU.
	reg [7:0]init_count	= 0;
	wire init_mem		= run && !init_count[7];
	wire [3:0]slot		= init_count[3:0];
	wire [2:0]op		= init_count[6:4];
	wire cr_op_write	= op == 2 || op == 3 || op == 6;
	reg cr_write		= 0;

	// Park the internal bus high during reads. Register data before the
	// output drivers turn on, including the zero bits of the CR command.
	(* preserve *) reg [15:0]cr_data	= 16'hffff;
	reg cr_ce_n							= 1, cr_we_n = 1, cr_oe_n = 1;

	// Decode one edge early so binary slot transitions cannot glitch WE/CE.
	always @(posedge sysclk)
	begin
		cr_ce_n		<= !init_mem || slot < 1 || slot >= 12;
		cr_we_n		<= !init_mem || !cr_op_write || slot < 3 || slot >= 10;
		cr_oe_n		<= !init_mem || cr_op_write || slot < 3 || slot >= 12;
		cr_write	<= init_mem && cr_op_write && slot < 14;

		if(slot == 0)
			cr_data <= cr_op_write ? (op == 3 ? 16'h00f0 : 16'h0000) : 16'hffff;
	end

	reg [15:0]cr0, cr1;

	always @(posedge sysclk)
	begin
		if(!run)
		begin
			init_count	<= 0;
			cr0			<= 0;
			cr1			<= 0;
		end
			else
		if(init_mem)
		begin
			init_count <= init_count + 1'b1;

			if(op == 7 && slot == 12)
			begin
				cr0	<= PSR0_D;
				cr1	<= PSR1_D;
			end
		end
	end

	assign PSR1_D = init_mem && cr_write ? cr_data : 16'bz;

	wire [31:0]diag_word = {cr0, cr1};
`else
	wire init_mem		= 0, cr_ce_n = 1, cr_we_n = 1, cr_oe_n = 1, cr_write = 0;
	wire [15:0]cr_data	= 0;
	wire [31:0]diag_word;
`endif
	assign PSR1_WEn	= init_mem ? cr_we_n : mem_we_n;
	assign PSR1_A	= init_mem ? 22'h3fffff : drawing ? video_addr : cpu_addr;
	assign PSR1_OEn	= init_mem ? cr_oe_n : drawing ? 1'b0 : poe;
	assign PSR1_CEn	= init_mem ? cr_ce_n : drawing ? video_ce_n : pce;

	wire lb_n, ub_n;

	assign PSR1_LBn	= init_mem ? cr_ce_n : drawing ? 1'b0 : lb_n;
	assign PSR1_UBn	= init_mem ? cr_ce_n : drawing ? 1'b0 : ub_n;

	video converter(

		.ce_n(video_ce_n),
		.clk(sysclk),
		.reset(!run),
		.submit(submit),
		.palette_wr(palette_wr),
`ifdef OPL2
		.brm_addr(BRM_A),
		.brm_data(BRM_D),
		.brm_byte_n(BRM_LBn),
		.brm_oe_n(BRM_OEn),
		.brm_we_n(BRM_WEn),
`endif
`ifdef VIDEO_PIPE
		.page_ok(cr1 == 16'h00f0),
`endif
		.palette_idx(palette_idx),
		.value(rv_data),
		.address(video_addr),
		.pixels(PSR1_D),
		.md_offset(addr[15:0]),
		.ack(wr_sync[2:1] == 2'b01 && addr_q == 24'h300004),
		.busy(busy),
		.pending(pending),
		.md_data(video_data)
	);

	wire [15:0]scan_code;

	mcv_rom scan_rom(

		.word_addr(addr[13:1]),
		.data(scan_code)
	);

	wire [15:0]md_mux = addr[23:14] == 10'h040 ? scan_code :
		addr == 24'h300000 ? md_read :
		addr == 24'h300004 ? {15'd0, pending} : video_data;

	assign MD_D		= MD_DDIR ? (run ? md_mux : PSR0_D) : 16'bz;
	assign PSR0_A	= init_mem ? 22'h3fffff : run ? fetch_address : {1'b0, MD_A[21:1]};
	assign PSR0_D	= init_mem && cr_write ? cr_data : 16'bz;
	assign PSR0_WEn	= init_mem ? cr_we_n : 1;
	assign PSR0_LBn	= init_mem ? cr_ce_n : 0;
	assign PSR0_UBn	= init_mem ? cr_ce_n : 0;
	assign PSR0_OEn	= init_mem ? cr_oe_n : run ? !fetch : MD_OEn;
	assign PSR0_CEn	= init_mem ? cr_ce_n : run ? !fetch : MD_CELn;

	wire [159:0]trace;
`ifndef PSRAM_PAGE
	assign diag_word = trace[159:128];
`endif
	wire uart_write, uart_ready;
	// Passive timing probe. One H40 scanline is 3420 master clocks.
	// Sample a word inside each DMA burst, away from CPU buffer reads.
	reg [2:0]vclk_sync, probe_sync;
	reg [7:0]probe_line;
	reg [15:0]ticks, origin;
	reg signed [15:0]lo, hi;
	reg [63:0]scan_stats;
	reg probing, valid_stats;
	wire signed [15:0]drift = ticks - origin;

	always @(posedge sysclk)
	begin
		vclk_sync	<= {vclk_sync[1:0], MD_VCLK};
		probe_sync	<= {probe_sync[1:0], MD_DDIR && addr[23:16] == 8'h20 && addr[5:0] == 6'h20};

		if(!run)
		begin
			ticks		<= 0;
			probing		<= 0;
			valid_stats	<= 0;
		end
			else
		begin
			if(vclk_sync[2:1] == 2'b01)
				ticks <= ticks + 16'd7;

			if(probe_sync[1:0] == 2'b01)
			begin
				if(addr[15:6] == 10'd8)
				begin
					origin		<= ticks + 16'd3420;
					probe_line	<= 1;
					lo			<= 0;
					hi			<= 0;
					probing		<= 1;
				end
					else
				if(probing && addr[15:6] == 10'd8 + probe_line)
				begin
					if(drift < lo)
						lo <= drift;

					if(drift > hi)
						hi <= drift;
					origin		<= origin + 16'd3420;
					probe_line	<= probe_line + 1'b1;

					if(probe_line == 191)
					begin
						scan_stats	<= {16'h4856, lo, hi, drift};
						valid_stats	<= 1;
						probing		<= 0;
					end
				end
			end
		end
	end

	debug_uart #(

		.HZ(HZ)
	) debug(

		.clk(sysclk),
		.tx(FPG_GPIO[0]),
		.wr(uart_write),
		.ready(uart_ready),
		.data(rv_data[7:0]),
		.state({reset, run, busy, pending, md_read[11:0], fifo_status[15:0],
			pi_debug[95:64], valid_stats ? scan_stats : pi_debug[63:0],
			trace[127:96], trace[63:0], diag_word})
	);

	rv_system #(

		.HZ(HZ)
	) system_i(

		.trace(trace),
		.clk(sysclk),
		.reset(!run || init_mem),
		.rom_addr(fetch_address),
`ifdef ALTERA_RESERVED_QIS
		.fm_clk(pll_clocks[1]),
`else
		.fm_clk(sysclk),
`endif
`ifdef PSRAM_PAGE
		.page0(cr0 == 16'h00f0),
		.page1(cr1 == 16'h00f0),
`endif
		.uart_write(uart_write),
		.uart_ready(uart_ready),
		.mclk(DAC_MCLK),
		.lrck(DAC_LRCK),
		.sdin(DAC_SDIN),
		.pa(cpu_addr),
		.pd(PSR1_D),
		.pce(pce),
		.poe(poe),
		.pwe(mem_we_n),
		.plb(lb_n),
		.pub_n(ub_n),
		.video_busy(busy),
		.video_drawing(drawing),
		.submit(submit),
		.palette_wr(palette_wr),
		.palette_idx(palette_idx),
		.fifo_status(fifo_status),
		.fifo_byte(fifo_byte),
		.cpu_push(cpu_push),
		.cpu_pop(cpu_pop),
		.sa(SRM_A),
		.sd(SRM_D),
		.sce(SRM_CEn),
		.soe(SRM_OEn),
		.swe(SRM_WEn),
		.slb(SRM_LBn),
		.sub_n(SRM_UBn),
		.rom_data(PSR0_D),
		.fetch(fetch),
		.pad(rv_read),
		.color(rv_data),
		.color_wr(rv_wr)
	);

endmodule

// 68000 instruction ROM on the cartridge bus, independent of both PSRAMs.
// The unrolled scan has 24 setup words and 29 words per line. Only the
// DMA source and the destination register differ between consecutive lines.
module mcv_rom(

	input  wire [12:0]word_addr,
	output reg [15:0]data

);

	wire [12:0]offset	= word_addr - 13'd24;
	wire [7:0]line_idx	= offset / 13'd29;
	wire [4:0]op		= offset - line_idx * 13'd29;
	wire [23:0]source	= 24'h200202 + {line_idx, 6'b0};

	always @*
	begin
		if(word_addr < 24)
		case(word_addr)
			0:data			= 16'h0c54; // cmpi.w #$0e00,(a4)
			1:data			= 16'h0e00;
			2:data			= 16'h6ffa; // ble.s
			21, 22:data		= 16'h4e71;
			23:data			= 16'hc140; // exg d0,d0
			default:data	= 16'h3480; // move.w d0,(a2)
		endcase
			else
		case(op)
			0:data			= 16'h3685;
			1, 4:data		= 16'h26bc;
			2:data			= 16'h9400;
			3:data			= {8'h95, source[8:1]};
			5:data			= {8'h96, source[16:9]};
			6:data			= {8'h97, 1'b0, source[23:17]};
			7:data			= 16'h3681; // display off
			8:data			= line_idx[0] ? 16'h2683 : 16'h2684;
			9:data			= line_idx == 191 ? 16'h4ed6 : 16'h3682; // jmp (a6) or display on
			27, 28:data		= 16'h4e71;
			default:data	= 16'h3480;
		endcase
	end

endmodule
