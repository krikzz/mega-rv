// Autonomous mono mixer. SRAM 0x58000..0x67fff contains a MUS event
// stream. Three 16 KiB slots starting at 0x68000 hold unsigned 11 kHz PCM.
module audio #(
	parameter integer HZ = 50000000
)(

	input  wire clk, reset, wr,
	input  wire [1:0]reg_no,
	input  wire [31:0]value,
	output wire [2:0]playing,
	output wire request,
	input  wire grant,
	output wire [17:0]address,
	input  wire [15:0]data,
	output wire mclk, lrck,
	output reg sdin

);

	// Same 512-phase clock and one-bit I2S delay as lib_base/audio_out.
	reg [26:0]divider;
	reg [8:0]phase;
	wire tick	= divider >= HZ;
	wire sample	= tick && phase == 511;
	assign mclk	= phase[0];
	assign lrck	= phase[8];

	reg signed [15:0]pcm;
	reg [15:0]osc[0:7];
	reg [11:0]pitch[0:7];
	reg [3:0]gain, volume[0:2];
	reg [14:0]pos[0:2], length[0:2];
	reg signed [7:0]level[0:2];
	reg [14:0]cursor, delay_ticks;
	reg [8:0]sub_tick;
	reg song, paused, looping;
	reg [1:0]quarter;
	reg [2:0]slot;
	reg [1:0]wait_count;
	wire [1:0]channel	= slot[1:0];
	wire [1:0]select_ch	= value[25:24];
	assign request		= slot < 4;
	assign address		= slot == 3 ? 18'h2c000 + cursor :
		18'h34000 + {channel, 13'd0} + pos[channel][13:1];

	wire [7:0]raw = pos[channel][0] ? data[15:8] : data[7:0];

	// Pipeline the adder tree. The inputs change once per audio sample.
	reg signed [16:0]part[0:10], mix_a[0:4], mix_b[0:2], sum;
	integer j;

	always @(posedge clk)
	begin
		for(j = 0; j < 3; j = j + 1)
			part[j] <= playing[j] ? level[j] * $signed({1'b0, volume[j]}) * 17'sd4 : 17'sd0;

		for(j = 0; j < 8; j = j + 1)
			part[j + 3] <= song && !paused && pitch[j] != 0
				? ($signed({1'b0, (osc[j][14:7] ^ {8 {osc[j][15]}})}) - 17'sd128) * $signed({1'b0, gain}) : 17'sd0;

		for(j = 0; j < 5; j = j + 1)
			mix_a[j] <= part[j * 2] + part[j * 2 + 1];
		mix_b[0]	<= mix_a[0] + mix_a[1];
		mix_b[1]	<= mix_a[2] + mix_a[3];
		mix_b[2]	<= mix_a[4] + part[10];
		sum			<= mix_b[0] + mix_b[1] + mix_b[2];
	end

	genvar g;

	generate
		for(g = 0; g < 3; g = g + 1)
		begin : active
			assign playing[g] = pos[g] < length[g];
		end
	endgenerate

	integer i;

	always @(posedge clk)
	begin
		if(reset)
		begin
			divider		<= 0;
			phase		<= 0;
			sdin		<= 0;
			pcm			<= 0;
			slot		<= 4;
			wait_count	<= 0;
			song		<= 0;
			paused		<= 0;
			looping		<= 0;
			cursor		<= 0;
			gain		<= 8;
			quarter		<= 0;
			sub_tick	<= 0;
			delay_ticks	<= 0;

			for(i = 0; i < 8; i = i + 1)
			begin
				osc[i]		<= 0;
				pitch[i]	<= 0;
			end

			for(i = 0; i < 3; i = i + 1)
			begin
				pos[i]		<= 0;
				length[i]	<= 0;
				level[i]	<= 0;
				volume[i]	<= 0;
			end
		end
			else
		begin
			divider <= divider + 27'd22579200 - (tick ? HZ : 27'd0);

			if(tick)
			begin
				phase <= phase + 1'b1;

				if(phase[3:0] == 15)
					sdin <= pcm[15 - phase[7:4]];
			end

			if(sample)
			begin
				pcm <= sum > 32767 ? 16'h7fff : sum < -32768 ? 16'h8000 : sum[15:0];

				for(i = 0; i < 8; i = i + 1)
					osc[i] <= osc[i] + pitch[i];
				quarter		<= quarter + 1'b1;
				slot		<= quarter == 0 ? 3'd0 : 3'd3;
				wait_count	<= 0;

				if(song && !paused && delay_ticks != 0)
				begin
					if(sub_tick == 314)
					begin
						delay_ticks	<= delay_ticks - 1'b1;
						sub_tick	<= 0;
					end
						else
						sub_tick <= sub_tick + 1'b1;
				end
			end
				else
			if(request && grant)
			begin
				if(wait_count != 2)
					wait_count <= wait_count + 1'b1;
				else
				begin
					wait_count	<= 0;
					slot		<= slot + 1'b1;

					if(slot < 3)
					begin
						if(playing[channel])
						begin
							level[channel]	<= raw ^ 8'h80;
							pos[channel]	<= pos[channel] + 1'b1;
						end
					end
						else
					if(song && !paused && delay_ticks == 0)
					begin
						cursor <= cursor + 1'b1;

						if(data == 16'h8000)
						begin
							cursor	<= 0;
							song	<= looping;

							for(i = 0; i < 8; i = i + 1)
								pitch[i] <= 0;
						end
							else
						if(data[15])
							delay_ticks <= data[14:0];
						else
						begin
							pitch[data[14:12]]	<= data[11:0];
							osc[data[14:12]]	<= 0;
							slot				<= 3;
						end
					end
				end
			end

			if(wr && reg_no == 0 && select_ch < 3)
			begin
				volume[select_ch] <= value[19:16];

				if(!value[31])
				begin
					pos[select_ch]		<= 0;
					length[select_ch]	<= value[14:0];
					level[select_ch]	<= 0;
				end
			end

			if(wr && reg_no == 1)
			begin
				if(value[2] || value[3])
					paused <= value[2];
				else
				begin
					song		<= value[0];
					looping		<= value[1];
					paused		<= 0;
					cursor		<= 0;
					delay_ticks	<= 0;
					sub_tick	<= 0;

					for(i = 0; i < 8; i = i + 1)
						pitch[i] <= 0;
				end
			end

			if(wr && reg_no == 2)
				gain <= value[3:0];
		end
	end

endmodule
