// Autonomous 8N1 telemetry, independent of CPU reset. Rounded divisor for 921600 baud.
module debug_uart #(
	parameter integer HZ = 50000000
)(

	input  wire clk,
	input  wire [255:0]state,
	output wire tx,
	input  wire wr,
	input  wire [7:0]data,
	output wire ready

);

	reg [21:0]timer = 0;
	reg [255:0]buffer;
	reg [6:0]remaining	= 0;
	reg [9:0]shift		= 10'h3ff;
	reg [3:0]bits		= 0;
	reg [6:0]divider	= 0;
	wire [7:0]digit		= {4'd0, buffer[255:252]};
	wire [7:0]ascii		= remaining == 67 ? 8'h3e :
		remaining == 2 ? 8'h0d : remaining == 1 ? 8'h0a :
		digit + (digit < 10 ? 8'h30 : 8'h37);

	assign tx		= shift[0];
	assign ready	= timer != 0 && remaining == 0 && divider == 0 && bits == 0;

	always @(posedge clk)
	begin
		timer <= timer + 1'b1;

		if(timer == 0)
		begin
			buffer		<= state;
			remaining	<= 67;
		end
			else
		if(wr && ready)
		begin
			divider	<= (HZ + 460800) / 921600 - 1;
			bits	<= 9;
			shift	<= {1'b1, data, 1'b0};
		end

		if(divider != 0)
			divider <= divider - 1'b1;
		else
		if(bits != 0)
		begin
			divider	<= (HZ + 460800) / 921600 - 1;
			bits	<= bits - 1'b1;
			shift	<= {1'b1, shift[9:1]};
		end
			else
		if(remaining != 0)
		begin
			divider		<= (HZ + 460800) / 921600 - 1;
			bits		<= 9;
			shift		<= {1'b1, ascii, 1'b0};
			remaining	<= remaining - 1'b1;

			if(remaining != 67)
				buffer <= {buffer[251:0], 4'd0};
		end
	end

endmodule
