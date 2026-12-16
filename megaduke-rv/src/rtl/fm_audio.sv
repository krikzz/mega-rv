// 85 MHz control/PCM and 21.25 MHz OPL2 clocks come from the same PLL.
// Commands are written ahead of playback so rendering jitter does not set tempo.
module fm_audio #(
	parameter integer HZ = 85000000
)(

	input  wire clk, fm_clk, reset, wr,
	input  wire [1:0]reg_no,
	input  wire [31:0]value,
	output wire [7:0]playing,
	output wire [7:0]second_half, lap,
	output wire [11:0]monitor,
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

	// Independent 8-bit bus gains. PCM is Q6, OPL2 is Q7.
	reg [7:0]fx_gain, fm_gain;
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
			fx_gain		<= 64;
			fm_gain			<= 128;
			gap			<= 0;
			delay_ticks	<= 0;
			sub_tick	<= 0;
		end
			else
		begin
			if(wr && reg_no == 2)
			begin
				if(value[31])
				begin
					fx_gain	<= value[15:8];
					fm_gain	<= value[7:0];
				end
				else
					fm_gain <= {value[3:0], 4'b0};
			end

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

	// SRAM byte offsets 0x60000..0x6ffff (0-3) and 0x40000..0x4ffff
	// (4-7). Leave the emergency stack between the banks untouched.
	reg [3:0]volume[0:7];
	reg [14:0]pos[0:7], length[0:7];
	reg [1:0]quarter, wait_count;
	reg [2:0]slot;
	reg scanning;
	wire [2:0]select_ch	= value[26:24];
	assign request		= scanning;
	assign address		= {1'b1, ~slot[2], 1'b0, slot[1:0], pos[slot][13:1]};

	wire [7:0]raw = pos[slot][0] ? data[15:8] : data[7:0];
	genvar g;

	generate
		for(g = 0; g < 8; g = g + 1)
		begin : active
			// Both cursors wrap at 32 KiB. Bit 14 distinguishes a full
			// 16 KiB ring from an empty one at the same SRAM address.
			assign playing[g]		= pos[g] != length[g];
			assign second_half[g]	= pos[g][13];
			assign lap[g]			= pos[g][14];
		end
	endgenerate

	// One shared multiplier. Only advance on completed SRAM reads.
	// Keep the previous sum at the DAC until all eight terms are ready.
	wire fetch = scanning && grant && wait_count == 2;
	reg signed [7:0]level;
	reg [3:0]gain;
	reg valid_level, last_level;
	reg signed [16:0]accum, effects;
	reg signed [15:0]pcm_l, pcm_r;
	wire signed [15:0]term = level * $signed({1'b0, gain}) * 16'sd4;
	assign monitor = pcm_l[15:4];
	reg signed [24:0]music, pcm_product;
	wire signed [16:0]scaled_fm = music[23:7];
	wire signed [18:0]scaled_pcm = pcm_product[24:6];
	reg signed [19:0]sum_l, sum_r;

	// At 255/255 the worst case is -244800 PCM and -65280 FM.
	// Continuous slopes 1, 1/2, 1/8, 1/64, 1/256 keep the output below 32768.
	function automatic [15:0]limitMix(input signed [19:0]x);
		if(x >= 20'sd131072)
			limitMix = (x >>> 8) + 20'sd31232;
		else if(x >= 20'sd65536)
			limitMix = (x >>> 6) + 20'sd29696;
		else if(x >= 20'sd32768)
			limitMix = (x >>> 3) + 20'sd22528;
		else if(x > 20'sd20480)
			limitMix = (x >>> 1) + 20'sd10240;
		else if(x <= -20'sd131072)
			limitMix = (x >>> 8) - 20'sd31232;
		else if(x <= -20'sd65536)
			limitMix = (x >>> 6) - 20'sd29696;
		else if(x <= -20'sd32768)
			limitMix = (x >>> 3) - 20'sd22528;
		else if(x < -20'sd20480)
			limitMix = (x >>> 1) - 20'sd10240;
		else
			limitMix = x[15:0];
	endfunction

	integer i;

	always @(posedge clk)
	begin
		valid_level	<= fetch;
		if(fetch)
		begin
			level		<= raw ^ 8'h80;
			gain		<= playing[slot] ? volume[slot] : 4'd0;
			last_level	<= slot == 7;
		end

		if(valid_level)
		begin
			if(last_level)
			begin
				effects	<= accum + term;
				accum	<= 0;
			end
				else
				accum	<= accum + term;
		end

		pcm_product	<= effects * $signed({1'b0, fx_gain});
		music		<= fm_sample * $signed({1'b0, fm_gain});
		sum_l	<= scaled_pcm + ((song && !paused) ? scaled_fm : 17'sd0);
		sum_r	<= scaled_pcm + ((song && !paused) ? scaled_fm : 17'sd0);

		if(reset)
		begin
			divider		<= 0;
			phase		<= 0;
			sdin		<= 0;
			pcm_l		<= 0;
			pcm_r		<= 0;
			scanning	<= 0;
			slot		<= 0;
			accum		<= 0;
			effects		<= 0;
			valid_level	<= 0;
			wait_count	<= 0;
			quarter		<= 0;

			for(i = 0; i < 8; i = i + 1)
			begin
				pos[i]		<= 0;
				length[i]	<= 0;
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
				pcm_l		<= limitMix(sum_l);
				pcm_r		<= limitMix(sum_r);
				quarter		<= quarter + 1'b1;
				slot		<= 0;
				scanning	<= quarter == 0;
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
					scanning	<= slot != 7;

					if(playing[slot])
					begin
						pos[slot]	<= pos[slot] + 1'b1;
					end
				end
			end

			if(wr && reg_no == 0)
			begin
				// Bit 30 publishes a new end cursor without touching the
				// reader (even on a simultaneous fetch) or the volume.
				if(!value[30])
					volume[select_ch] <= value[19:16];

				if(!value[31])
				begin
					if(!value[30])
						pos[select_ch] <= 0;
					length[select_ch]	<= value[14:0];
				end
			end
		end
	end

endmodule
