`timescale 1ns/1ps
// Dual-core regression: terminal -> audio HOME -> synth -> bank -> Ctrl+C back to
// terminal -> time -> DAW -> desktop -> player -> wave -> peaks -> Esc -> warm reset.
// Full-song/progress/parameter coverage is in the x86 host model test; this bench
// exercises real PS/2 make/extended/Esc/Ctrl+C codes, VGA cells and audio MMIO.
module audio_top_test;
    reg clk100 = 0;
    reg [15:0] sw = 16'h8001;
    always #5 clk100 = ~clk100;
    tri1 mdio;
    wire ps2_clk, ps2_data, hs, vs, pwm, sd;
    wire [15:0] led;
    wire [3:0] r, g, b;
    ps2_keyboard_model #(.kbd_clk_period(2000)) keys(ps2_clk, ps2_data);
    lab12_top #(.TIMER_HZ(200000)) dut(
        .CLK100MHZ(clk100), .SW(sw), .PS2_CLK(ps2_clk), .PS2_DATA(ps2_data),
        .BTNC(1'b0),.BTNU(1'b0),.BTND(1'b0),.BTNL(1'b0),.BTNR(1'b0),
        .ETH_MDIO(mdio),.ETH_CRSDV(1'b0),.ETH_RXERR(1'b0),.ETH_RXD(2'b0),.LED(led), .VGA_R(r), .VGA_G(g), .VGA_B(b), .VGA_HS(hs), .VGA_VS(vs),
        .AUD_PWM(pwm), .AUD_SD(sd));

    synth_smoke_test meter(dut.eth_clk,dut.music.sample_write,pwm,sd,dut.music.wdata[7:0]);
    reg [9:0] x_d,x_q,y_d,y_q;
    reg visible_d,visible_q;
    always @(posedge dut.clk) begin
        x_d<=dut.x; y_d<=dut.y; visible_d<=dut.valid;
        x_q<=x_d; y_q<=y_d; visible_q<=visible_d;
        if (!dut.reset && (^dut.pc)===1'bx) $fatal(1,"undefined terminal PC");
    end
    task capture;
        input [8*64-1:0] filename;
        integer fp,n;
        begin
            fp=$fopen(filename,"w");
            if (!fp) $fatal(1,"VGA capture");
            n=0;
            wait(visible_q && !x_q && !y_q);
            while(n<640*480) begin
                @(negedge dut.clk);
                if(visible_q) begin
                    if ((^{r,g,b})===1'bx || dut.screen.opaque_q) $fatal(1,"audio scanout");
                    $fdisplay(fp,"%03x",{r,g,b});
                    n=n+1;
                end
            end
            $fclose(fp);
        end
    endtask
    function [7:0] app_char;
        input integer arow, col;
        integer phys;
        reg [31:0] word_data;
        begin
            phys = arow == 0 ? 127 : arow - 1;
            word_data = dut.screen.inspect_word(phys * 64 + col / 2);
            if (dut.music_active) app_char = dut.screen.music_cells[arow*128+col][7:0];
            else app_char = col % 2 ? word_data[23:16] : word_data[7:0];
        end
    endfunction
    function integer slen;
        input [8*80-1:0] s;
        begin
            slen = 0;
            while (s != 0) begin slen = slen + 1; s = s >> 8; end
        end
    endfunction
    function integer at;
        input integer arow, col;
        input [8*80-1:0] s;
        integer i, n;
        begin
            n = slen(s);
            at = 1;
            for (i = 0; i < n; i = i + 1)
                if (app_char(arow, col+i) !== ((s >> (8*(n-1-i))) & 8'hff)) at = 0;
        end
    endfunction
    function integer has;
        input integer arow;
        input [8*80-1:0] s;
        integer c, hit;
        begin
            has = 0;
            for (c = 0; c + slen(s) <= 70; c = c + 1)
                if (at(arow, c, s)) has = 1;
        end
    endfunction
    task wait_has;
        input integer arow, limit;
        input [8*80-1:0] s;
        integer waited;
        begin
            waited = 0;
            while (!has(arow, s) && waited < limit) begin
                repeat (512) @(negedge dut.clk);
                waited = waited + 512;
            end
            $display("check row %0d %0s at %t",arow,s,$time);
            if (!has(arow, s)) begin
                $display("TIMEOUT row=%0d wanted=%0s", arow, s);
                $display("main=%h music=%h status=%h sample=%h",dut.pc,dut.music.pc,dut.music_status,dut.music.audio.pending);
                for (waited=0;waited<70;waited=waited+1) $write("%c",app_char(arow,waited));
                $display("");
                for (waited=0;waited<70;waited=waited+1) $write("%c",app_char(28,waited));
                $display("");
                $fatal(1, "wait_has timeout");
            end
        end
    endtask
    task wait_cell;
        input integer arow, col, limit;
        input [7:0] value;
        integer waited;
        begin
            waited = 0;
            while (app_char(arow, col) !== value && waited < limit) begin
                repeat (512) @(negedge dut.clk);
                waited = waited + 512;
            end
            if (app_char(arow, col) !== value)
                $fatal(1, "wait_cell timeout row=%0d col=%0d", arow, col);
        end
    endtask
    task wait_nonmid;
        input integer limit;
        integer waited;
        begin
            waited = 0;
            while (dut.music.audio.pending === 8'h80 && waited < limit) begin
                repeat (512) @(negedge dut.clk);
                waited = waited + 512;
            end
            if (dut.music.audio.pending === 8'h80) $fatal(1, "engine did not publish sound");
        end
    endtask
    task wait_mid;
        input integer limit;
        integer waited;
        begin
            waited = 0;
            while (dut.music.audio.pending !== 8'h80 && waited < limit) begin
                repeat (512) @(negedge dut.clk);
                waited = waited + 512;
            end
            if (dut.music.audio.pending !== 8'h80) $fatal(1, "engine did not return to silence");
        end
    endtask
    function [7:0] scan;
        input [7:0] ch;
        begin
            case (ch)
                "a": scan='h1c; "b": scan='h32; "c": scan='h21; "d": scan='h23;
                "e": scan='h24; "f": scan='h2b; "g": scan='h34; "h": scan='h33;
                "i": scan='h43; "j": scan='h3b; "k": scan='h42; "l": scan='h4b;
                "m": scan='h3a; "n": scan='h31; "o": scan='h44; "p": scan='h4d;
                "q": scan='h15; "r": scan='h2d; "s": scan='h1b; "t": scan='h2c;
                "u": scan='h3c; "v": scan='h2a; "w": scan='h1d; "x": scan='h22;
                "y": scan='h35; "z": scan='h1a; " ": scan='h29; "-": scan='h4e;
                "0": scan='h45; "1": scan='h16; "2": scan='h1e; "3": scan='h26;
                "4": scan='h25; "5": scan='h2e; "6": scan='h36; "7": scan='h3d;
                "8": scan='h3e; "9": scan='h46;
                default: scan=0;
            endcase
        end
    endfunction
    task type_text;
        input [8*80-1:0] s;
        integer i;
        reg [7:0] code;
        begin
            for (i = slen(s)-1; i >= 0; i = i - 1) begin
                code = scan(s >> (8*i));
                if (!code) $fatal(1,"unsupported test key");
                keys.kbd_sendcode(code);
            end
        end
    endtask
    task enter; begin keys.kbd_sendcode(8'h5a); end endtask
    task ctrl_c; begin
        keys.kbd_sendcode(8'h14); // left Ctrl make
        keys.kbd_sendcode(8'h21); // c make while Ctrl held -> 0x03
        keys.kbd_sendcode(8'hf0); keys.kbd_sendcode(8'h21);
        keys.kbd_sendcode(8'hf0); keys.kbd_sendcode(8'h14);
    end endtask
    task arrow_up; begin
        keys.kbd_sendcode(8'he0); keys.kbd_sendcode(8'h75);
        keys.kbd_sendcode(8'he0); keys.kbd_sendcode(8'hf0); keys.kbd_sendcode(8'h75);
    end endtask
    task esc; begin
        keys.kbd_sendcode(8'h76);
        keys.kbd_sendcode(8'hf0); keys.kbd_sendcode(8'h76);
    end endtask

    initial begin
        #400 sw[0] = 0;
        wait_has(1, 800000, "> ");
        type_text("audio"); enter;
        wait(dut.music_active);
        if (sd !== 1'b1) repeat(8) @(posedge dut.eth_clk);
        if (sd !== 1'b1) $fatal(1,"no amplifier enable");
        wait_has(26, 800000, "CMDS: play | synth");
        wait_has(2, 800000, "R E A L - T I M E   A U D I O");
        wait_has(27, 800000, "audio>");
        if (dut.music.audio.pending !== 8'h80) $fatal(1, "HOME is not outputting midpoint silence");
        if (app_char(0, 0) !== 8'h2b || app_char(0, 69) !== 8'h2b)
            $fatal(1, "HOME 70-column top border missing");

        type_text("synth"); enter;
        wait_has(1, 800000, "SYNTH / FX");
        wait_has(25, 800000, "CMDS: set/adjust <p> <v>");
        wait_has(7, 800000, "delay_ms");
        wait_nonmid(2000000);

        repeat(100000) @(posedge dut.eth_clk);
        meter.check_stream;
        capture("synth_rgb.hex");
        sw[15]=0;
        repeat(6) @(posedge dut.eth_clk);
        if (sd!==0) $fatal(1,"SW15 mute");
        sw[15]=1;
        type_text("view bank"); enter;
        wait_has(1, 800000, "SYNTH / BANK");
        wait_has(6, 800000, "square-lead");
        wait_cell(21, 2, 800000, ">");
        wait_cell(21, 7, 800000, "*");
        arrow_up;
        wait_cell(20, 2, 800000, ">");
        // Up only moves '>'; the sounding selection '*' stays on entry 18 until Enter.
        wait_cell(21, 7, 800000, "*");
        esc;
        wait_has(1, 800000, "SYNTH / FX");

        type_text("set vol 100"); enter;
        wait_has(28, 800000, "OK: vol 150 -> 100 (next note)");
        wait_has(1, 800000, "SYNTH / WAVE");
        wait_has(8, 800000, "100");
        type_text("save labtone"); enter;
        wait_has(28, 800000, "OK: saved as labtone");
        ctrl_c;
        wait_has(0, 800000, "terminal");
        wait_has(1, 800000, "> audio");
        wait_has(2, 800000, "> ");
        wait_mid(2000000);
        if (sd !== 0) $fatal(1,"amplifier not muted");

        type_text("time"); enter;
        wait_has(3, 800000, "Uptime:");
        wait_has(4, 800000, "> ");
        type_text("audio"); enter;
        wait(dut.music_active);
        wait_has(26, 800000, "CMDS: play | synth");
        type_text("daw"); enter;
        wait_has(1, 800000, "SIMPLE DAW / OVERVIEW");
        type_text("bpm 300"); enter;
        wait_has(1,800000,"BPM 300");
        type_text("bpm 120"); enter;
        wait_has(1,800000,"BPM 120");
        type_text("new organ"); enter;
        wait_has(28, 800000, "OK: track 00 created");
        type_text("enter 0"); enter;
        wait_has(1, 800000, "SIMPLE DAW / TRACK 00");
        type_text("set 0 4 c4"); enter;
        wait_has(28, 800000, "OK: set tick");
        type_text("many 4 2 2 6 e4 g4 c5"); enter;
        wait_has(28, 800000, "OK: many wrote 006");
        capture("daw_rgb.hex");
        ctrl_c;
        wait_has(26, 800000, "CMDS: play | synth");
        type_text("quit"); enter;
        wait_has(0, 800000, "terminal");
        wait_has(5, 800000, "> ");
        wait_mid(2000000);

        type_text("desktop"); enter;
        wait_has(0, 800000, "Desktop");
        wait(dut.screen.show_mascot);
        type_text("a"); wait(dut.music_active);
        wait_has(26, 800000, "CMDS: play | synth");
        type_text("play"); enter;
        wait_has(2, 800000, "AUDIO / PLAYER");
        wait_has(15, 800000, "Brainiac Maniac");
        wait_nonmid(2000000);
        repeat(50000) @(posedge dut.clk);
        if (!dut.player || dut.music_cursor!==16'hc001) $fatal(1,"default visual");
        // Full playback history by default. The optional quick run exercises
        // both real VGA views and exit paths after the first two peak windows.
`ifdef QUICK_AUDIO
        wait(dut.scope.filled==2);
`else
        wait(dut.scope.filled==32);
`endif
        if (led===16'd0 || dut.elapsed!==16'h0000) $fatal(1,"level / MM.SS");
        repeat(440000) @(posedge dut.clk);
        capture("audio_rgb.hex");
        if (!dut.scope.filled || !dut.scope.samples) $fatal(1,"empty sample history");
        type_text("w");
        repeat(50000) @(posedge dut.clk);
        if (dut.music_cursor!==16'hc002) $fatal(1,"wave shortcut");
        capture("wave_rgb.hex");
        type_text("v");
        repeat(50000) @(posedge dut.clk);
        if (dut.music_cursor!==16'hc001) $fatal(1,"bars shortcut");
        esc; wait_has(26,800000,"CMDS: play | synth");
        if (dut.player || led!==dut.panel.leds) $fatal(1,"display override not restored");
        wait_mid(800000);
        esc;
        wait_has(0, 800000, "Desktop");
        wait_mid(800000);
        esc;
        wait_has(0, 800000, "terminal");
        wait_has(6, 800000, "> ");
        wait_has(1, 800000, "> audio");
        // Direct exit must release the player overlay even on immediate re-entry.
        type_text("audio"); enter; wait(dut.music_active);
        wait_has(26,800000,"CMDS: play | synth");
        type_text("play"); enter; wait(dut.player);
        ctrl_c; wait(!dut.music_active);
        repeat(10) @(posedge dut.clk);
        if (dut.music_cursor!==16'hc000 || led!==dut.panel.leds)
            $fatal(1,"stale player selection after Ctrl+C");
        // Tone bank persists across mode switches but resets on SW0.
        type_text("audio"); enter; wait(dut.music_active);
        type_text("synth"); enter;
        wait_has(1,800000,"SYNTH / FX");
        type_text("view bank"); enter;
        wait_has(1,800000,"BANK 19/32");
        sw[0]=1;
        repeat (16) @(posedge dut.clk);
        if (sd!==0 || dut.music_active!==0) $fatal(1,"reset during playback");
        sw[0]=0;
        wait(dut.screen.cursor===16'h8003);
        type_text("audio"); enter; wait(dut.music_active);
        type_text("synth"); enter;
        wait_has(1,800000,"SYNTH / FX");
        type_text("view bank"); enter;
        wait_has(1,800000,"BANK 18/32");
        ctrl_c; wait_has(0,800000,"terminal");
        $display("PASS audio_top_test: terminal history, synth/bank, DAW, desktop, player and mute");
        $finish;
    end
    initial #1200000000 $fatal(1, "audio_top_test global timeout");
endmodule
