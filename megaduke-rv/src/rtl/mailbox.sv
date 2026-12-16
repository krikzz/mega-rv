// Synchronous bus adapters must supply one-cycle write strobes.
// md_addr is a byte address. md_wr denotes a complete 16-bit write.
// rv_wr is decoded upstream at 0x10000000.
module md_mailbox #(
	parameter integer HZ = 85000000
)(

	input  logic clk, reset,
	input  logic md_wr,
	input  logic [23:0]md_addr,
	input  logic [15:0]md_data,
	output logic [15:0]md_read,
	output logic rv_run,
	input  logic rv_wr,
	input  logic [31:0]rv_data,
	output logic [31:0]rv_read

);

	logic [11:0]pad;
	logic [11:0]color;
	logic [16:0]divider;
	logic [12:0]millis;
	logic [6:0]published;

	assign md_read	= {4'b0, color};
	assign rv_read	= {published, millis, pad};

	// M68K acknowledges only after both VRAM halves and the plane flip.
	always_ff @(posedge clk)
	begin
		if(reset)
		begin
			divider		<= 0;
			millis		<= 0;
			published	<= 0;
		end
			else
		begin
			if(divider == HZ / 1000 - 1)
			begin
				divider	<= 0;
				millis	<= millis + 1'b1;
			end
				else
				divider <= divider + 1'b1;

			if(rv_run && md_wr && md_addr == 24'h300004)
				published <= published + 1'b1;
		end
	end

	always_ff @(posedge clk)
	begin
		if(reset)
		begin
			rv_run	<= 0;
			pad		<= 0;
			color	<= 12'h00e;
		end
			else
		begin
			if(md_wr && md_addr == 24'h300002 && md_data == 16'h4d44)
				rv_run <= 1;

			if(rv_run && md_wr && md_addr == 24'h300000)
				pad <= md_data[11:0];

			if(rv_run && rv_wr)
				color <= rv_data[11:0] & 12'heee;
		end
	end

endmodule
