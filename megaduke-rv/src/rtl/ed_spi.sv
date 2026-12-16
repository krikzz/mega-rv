// EverDrive Pro PI FIFO protocol, based on mega-ed-pub lib_base/pi.sv.
// The MCU supplies MSB-first bytes and a little-endian address.
// The MCU clocks an extra byte at the end of each write. Commit each byte
// on the next byte's first clock, as in lib_base/pi.sv (wr_ok).
module ed_spi(

	output wire [95:0]debug,
	output wire cfg_reset,
	input  wire clk, reset, mosi, ss, spi_clk,
	output wire miso, empty,
	input  wire cpu_push, cpu_pop,
	input  wire [7:0]cpu_byte,
	output wire [7:0]rx_byte,
	output wire [31:0]status

);
`ifdef MEGA_L1_16
	// PI reads request at most 512 bytes. Free one M9K for I-cache tags.
	localparam integer RX_BITS = 10;
`else
	localparam integer RX_BITS = 11;
`endif
	localparam integer RX_MAX = (1 << RX_BITS) - 1;
	reg [7:0]rx[0:RX_MAX], tx[0:2047];
	reg [RX_BITS - 1:0]rp, wp;
	reg [10:0]tr, tw;
	reg [7:0]tx_byte, rx_head;
	reg overflow;
	wire [RX_BITS - 1:0]used	= wp - rp;
	wire [10:0]count			= used;
	wire tx_full				= (tw + 11'd1) == tr;
	assign empty				= tr == tw;
	assign status				= {18'd0, overflow, tx_full, empty, count};
	assign rx_byte				= count == 0 ? 8'd0 : rx_head;

	reg [7:0]shift_in, shift_out, cmd;
	reg [31:0]address;
	reg [2:0]bit_no, field;
	reg [7:0]captured, response;
	reg write_valid, read_valid, response_valid;

	// edlink DEV_MEGA.ConfigReset writes zeros through the control byte
	// at 0x018000ff. Keep this path active when the console is held reset.
	reg cfg_toggle		= 0;
	reg [2:0]cfg_sync	= 0;

	always @(negedge spi_clk)
	if(!ss && field == 5 && bit_no == 7 && cmd == 8'ha0 &&
		address == 32'h018000ff && shift_in == 0)
		cfg_toggle <= !cfg_toggle;

	always @(posedge clk)
		cfg_sync <= {cfg_sync[1:0], cfg_toggle};

	assign cfg_reset = cfg_sync[2] != cfg_sync[1];

	reg pushed	= 0, popped = 0;
	wire fifo	= address[24:16] == 9'h181;
	assign miso	= ss ? 1'bz : shift_out[7];

	always @(posedge spi_clk)
		shift_in <= {shift_in[6:0], mosi};

	always @(negedge spi_clk or posedge ss)
	begin
		if(ss)
		begin
			write_valid	<= 0;
			read_valid	<= 0;
			bit_no		<= 0;
			field		<= 0;
			shift_out	<= 8'hff;
		end
			else
		begin
			bit_no		<= bit_no + 1'b1;
			shift_out	<= {shift_out[6:0], 1'b1};

			if(bit_no == 7)
			begin
				write_valid	<= field == 5 && fifo && cmd == 8'ha0;
				read_valid	<= field == 5 && fifo && cmd == 8'ha1 && response_valid;

				if(field == 5 && fifo && cmd == 8'ha1)
					shift_out <= response;

				if(field < 5)
					field <= field + 1'b1;

				case(field)
					0:cmd				<= shift_in;
					1:address[7:0]		<= shift_in;
					2:address[15:8]		<= shift_in;
					3:address[23:16]	<= shift_in;
					4:address[31:24]	<= shift_in;
					default:address		<= address + 1'b1;
				endcase
			end
		end
	end

	// Toggle events stay stable across chip-select gaps. Hold the payload
	// until the next complete SPI byte (at least eight system clocks).

	always @(negedge spi_clk)
	begin
		if(!ss && bit_no == 0 && write_valid)
			pushed <= !pushed;

		// The last speculative response is never clocked out by the MCU.
		if(!ss && bit_no == 0 && read_valid)
			popped <= !popped;

		if(!ss && field == 5 && fifo)
		begin
			if(cmd == 8'ha0 && bit_no == 7)
				captured <= shift_in;

			if(cmd == 8'ha1 && bit_no == 5)
			begin
				response		<= empty ? 8'hff : tx_byte;
				response_valid	<= !empty;
			end
		end
	end

	reg [2:0]push_sync	= 0, pop_sync = 0;
	wire push			= push_sync[2] != push_sync[1];
	wire pop			= pop_sync[2] != pop_sync[1];
	reg [31:0]last_in, last_out;

	always @(posedge clk)
	begin
		if(reset)
		begin
			last_in		<= 0;
			last_out	<= 0;
		end
			else
		begin
			if(push)
				last_in <= {last_in[23:0], captured};

			if(pop)
				last_out <= {last_out[23:0], response};
		end
	end

	assign debug = {tw[7:0], tr[7:0], wp[7:0], rp[7:0], last_out, last_in};

	always @(posedge clk)
	begin
		push_sync	<= {push_sync[1:0], pushed};
		pop_sync	<= {pop_sync[1:0], popped};
		tx_byte		<= tx[tr];
		rx_head		<= rx[rp];

		if(reset)
		begin
			rp			<= 0;
			wp			<= 0;
			tr			<= 0;
			tw			<= 0;
			overflow	<= 0;
		end
			else
		begin
			if(cpu_push && !tx_full)
			begin
				tx[tw]	<= cpu_byte;
				tw		<= tw + 1'b1;
			end

			if(pop && !empty)
				tr <= tr + 1'b1;

			if(push && count != RX_MAX)
			begin
				rx[wp]	<= captured;
				wp		<= wp + 1'b1;
			end

			if(cpu_pop && count != 0)
				rp <= rp + 1'b1;

			if((push && count == RX_MAX) || (cpu_push && tx_full))
				overflow <= 1;
		end
	end

endmodule
