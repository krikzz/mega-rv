// 85 MHz control/PCM and 21.25 MHz OPL2 clocks come from the same PLL.
// Commands are written ahead of playback so rendering jitter does not set tempo.
module fm_audio #(
	parameter integer HZ = 85000000
)(

	input  wire clk, fm_clk, reset, wr,
	input  wire [1:0]reg_no,
	input  wire [31:0]value,
	output wire [3:0]playing,
	output wire [9:0]queued,
	output wire request,
	input  wire grant,
	output wire [17:0]address,
	input  wire [15:0]data,
	output wire mclk, lrck,
	output reg sdin

);

	reg [26:0]divider;
	reg [8:0]phase;
	wire tick	= divider >= HZ;
	wire sample	= tick && phase == 511;
	assign mclk	= phase[0];
	assign lrck	= phase[8];

	// bit 17 selects a delay in 140 Hz MUS ticks. Other words are
	// {bank, register, value}. The FIFO reserves one slot to distinguish full.
	reg [17:0]fifo[0:1023];
	reg [9:0]wp, rp;
	reg [17:0]head;
	reg head_valid;
	reg [16:0]payload;
	reg toggle, song, paused;

	// Q18 coefficient: menu gain / 8 scaled by 10^(-12/20).
	// round(2^15 * 10^(-12/20)) = 8231, max 15 * 8231 fits signed 18 bits.
	localparam signed [17:0]FM_STEP = 18'sd8231;
	reg signed [17:0]fm_gain;
	reg [8:0]sub_tick;
	reg [16:0]delay_ticks;
	reg [7:0]gap;

	assign queued = wp - rp;

	always @(posedge clk)
	begin
		head		<= fifo[rp];
		head_valid	<= rp != wp;

		if(wr && reg_no == 1 && value[31])
			fifo[wp] <= value[17:0];

		if(reset)
		begin
			wp			<= 0;
			rp			<= 0;
			toggle		<= 0;
			song		<= 0;
			paused		<= 0;
			fm_gain		<= 8 * FM_STEP;
			gap			<= 0;
			delay_ticks	<= 0;
			sub_tick	<= 0;
		end
			else
		begin
			if(wr && reg_no == 2)
				fm_gain <= $signed({1'b0, value[3:0]}) * FM_STEP;

			if(song && !paused)
			begin
				if(sample)
				begin
					sub_tick <= sub_tick == 314 ? 0 : sub_tick + 1'b1;

					if(sub_tick == 314 && delay_ticks != 0)
						delay_ticks <= delay_ticks - 1'b1;
				end

				if(gap != 0)
					gap <= gap - 1'b1;
				else
				if(head_valid && rp != wp && delay_ticks == 0)
				begin
					rp	<= rp + 1'b1;
					gap	<= 31;

					if(head[17])
						delay_ticks <= head[16:0];
					else
					begin
						payload	<= head[16:0];
						toggle	<= !toggle;
					end
				end
			end

			if(wr && reg_no == 1)
			begin
				if(value[31])
					wp <= wp + 1'b1;
				else
				if(value[2] || value[3])
					paused <= value[2];
				else
				begin
					paused		<= 0;
					song		<= value[0];
					gap			<= 255;
					delay_ticks	<= 0;
					sub_tick	<= 0;

					if(!value[0])
					begin
						wp	<= 0;
						rp	<= 0;
					end
				end
			end
		end
	end

	// A command remains stable for 8 FM clocks. Detect its toggle only
	// after the payload is registered in the FM domain.
	reg [16:0]command;
	reg seen, event_q;
	reg stop_fm			= 1, pause_fm = 0;
	reg [8:0]fm_count	= 0;
	wire signed [23:0]fm_mono;
	wire valid;

	always @(posedge fm_clk)
	begin
		stop_fm		<= reset || !song;
		pause_fm	<= paused;
		command		<= payload;
		event_q		<= toggle;
		seen		<= event_q;

		if(stop_fm || fm_count == 426)
			fm_count <= 0;
		else
		if(!pause_fm)
			fm_count <= fm_count + 1'b1;
	end

	channels synth(

		.clk(fm_clk),
		.clk_dac(fm_clk),
		.reset(stop_fm),
		.opl2_reg_wr({!stop_fm && event_q != seen && !command[16], command[15:0]}),
		.sample_clk_en(!stop_fm && !pause_fm && fm_count == 426),
		.sample_valid(valid),
		.sample(fm_mono)
	);

	reg signed [15:0]fm_sample;

	always @(posedge fm_clk)
	begin
		if(stop_fm)
			fm_sample <= 0;
		else
		if(valid)
			fm_sample <= fm_mono[20:5];
	end

	reg [3:0]volume[0:3];
	reg [14:0]pos[0:3], length[0:3];
	reg signed [7:0]level[0:3];
	reg [1:0]quarter, wait_count;
	reg [2:0]slot;
	wire [1:0]channel	= slot[1:0];
	wire [1:0]select_ch	= value[25:24];
	assign request		= slot < 4;
	assign address		= 18'h34000 + {channel, 13'd0} + pos[channel][13:1];

	wire [7:0]raw = pos[channel][0] ? data[15:8] : data[7:0];
	genvar g;

	generate
		for(g = 0; g < 4; g = g + 1)
		begin : active
			assign playing[g] = pos[g] < length[g];
		end
	endgenerate

	reg signed [15:0]part[0:3], pcm_l, pcm_r;
	reg signed [33:0]music;
	wire signed [15:0]scaled_fm = music[33:18];
	reg signed [17:0]effects;
	reg signed [18:0]sum_l, sum_r;

	function automatic [15:0]clip(input  signed [18:0]x);
		clip = x > 32767 ? 16'h7fff : x < -32768 ? 16'h8000 : x[15:0];
	endfunction

	integer i;

	always @(posedge clk)
	begin
		for(i = 0; i < 4; i = i + 1)
			part[i] <= playing[i] ? level[i] * $signed({1'b0, volume[i]}) * 16'sd4 : 0;
		effects	<= part[0] + part[1] + part[2] + part[3];
		music	<= fm_sample * fm_gain;
		sum_l	<= effects + ((song && !paused) ? scaled_fm : 16'sd0);
		sum_r	<= effects + ((song && !paused) ? scaled_fm : 16'sd0);

		if(reset)
		begin
			divider		<= 0;
			phase		<= 0;
			sdin		<= 0;
			pcm_l		<= 0;
			pcm_r		<= 0;
			slot		<= 4;
			wait_count	<= 0;
			quarter		<= 0;

			for(i = 0; i < 4; i = i + 1)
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
					sdin <= phase[8] ? pcm_r[15 - phase[7:4]] : pcm_l[15 - phase[7:4]];
			end

			if(sample)
			begin
				pcm_l		<= clip(sum_l);
				pcm_r		<= clip(sum_r);
				quarter		<= quarter + 1'b1;
				slot		<= quarter == 0 ? 0 : 4;
				wait_count	<= 0;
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

					if(playing[channel])
					begin
						level[channel]	<= raw ^ 8'h80;
						pos[channel]	<= pos[channel] + 1'b1;
					end
				end
			end

			if(wr && reg_no == 0)
			begin
				volume[select_ch] <= value[19:16];

				if(!value[31])
				begin
					pos[select_ch]		<= 0;
					length[select_ch]	<= value[14:0];
					level[select_ch]	<= 0;
				end
			end
		end
	end

endmodule
