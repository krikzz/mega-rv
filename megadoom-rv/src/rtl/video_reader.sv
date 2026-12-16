// Stream consecutive 72-pixel runs. CE stays low only within a page.
module video_reader(

	input  wire clk, reset, start, page_ok,
	input  wire [21:0]first,
	input  wire last_run,
	output wire advance_run,
	input  wire [15:0]pixels,
	output reg [21:0]address,
	output reg ce_n,
	output wire valid,
	output wire [7:0]idx

);

	reg [5:0]word_no;
	reg [3:0]ticks;
	reg [15:0]word_data;
	reg [1:0]bytes_valid;
	wire capture = !ce_n && ticks == 1;

	// first is sampled before run_no advances. After the final capture
	// keep the address for one clock, then set up the next one for one.
	reg final_run;

	assign advance_run	= start || ticks == 11;
	assign valid		= |bytes_valid;
	assign idx			= bytes_valid[0] ? word_data[7:0] : word_data[15:8];

	always @(posedge clk)
	begin
		if(reset)
		begin
			ticks		<= 0;
			ce_n		<= 1;
			bytes_valid	<= 0;
		end
			else
		begin
			bytes_valid <= {bytes_valid[0], capture};

			if(capture)
				word_data <= pixels;

			if(advance_run)
			begin
				final_run	<= last_run;
				word_no		<= 0;
				address		<= first;
				ticks		<= 9;
				ce_n		<= 1;
			end
				else
			if(ticks != 0)
			begin
				if(ticks == 10)
				begin
					address	<= address + 1'b1;
					ticks	<= 9;
				end
					else
				if(ce_n)
					ce_n <= 0;
				else
				if(ticks != 1)
					ticks <= ticks - 1'b1;
				else
				if(word_no == 35)
				begin
					ticks	<= final_run ? 0 : 11;
					ce_n	<= 1;
				end
					else
				begin
					word_no <= word_no + 1'b1;

					if(!page_ok || &address[3:0])
					begin
						ce_n	<= 1;
						ticks	<= 10;
					end
						else
					begin
						address	<= address + 1'b1;
						ticks	<= 4;
					end
				end
			end
		end
	end

endmodule
