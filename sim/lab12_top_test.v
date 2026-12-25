`timescale 1ns/1ps
module lab12_top_test #(parameter BOOT_ONLY=0);
    reg clk100 = 0;
    reg [15:0] sw = 1;
    reg [4:0] buttons=0;
    wire [15:0] led;
    wire [7:0] an;
    wire [6:0] seg;
    wire dp;
    always #5 clk100 = ~clk100;
    tri1 mdio;
    wire ps2_clk, ps2_data, hs, vs;
    wire [3:0] r, g, b;
    localparam SECOND_TICKS = 200000;
    ps2_keyboard_model #(.kbd_clk_period(2000)) keys(ps2_clk, ps2_data);
    wire refclk, rst_n, mdc, txen, crs;
    wire [1:0] txd,rxd;
    rmii_peer peer(refclk,rst_n,mdc,txen,txd,mdio,crs,rxd);
    lab12_top #(.TIMER_HZ(SECOND_TICKS)) dut(
        .ETH_MDIO(mdio),.ETH_CRSDV(crs),.ETH_RXERR(1'b0),.ETH_RXD(rxd),
        .ETH_REFCLK(refclk),.ETH_MDC(mdc),.ETH_RSTN(rst_n),.ETH_TXEN(txen),.ETH_TXD(txd),
        .CLK100MHZ(clk100), .SW(sw), .PS2_CLK(ps2_clk), .PS2_DATA(ps2_data),
        .LED(led),.AN(an),.SEG(seg),.DP(dp),
        .BTNC(buttons[0]),.BTNU(buttons[1]),.BTND(buttons[2]),.BTNL(buttons[3]),.BTNR(buttons[4]), .VGA_R(r), .VGA_G(g), .VGA_B(b), .VGA_HS(hs), .VGA_VS(vs));

    // Keep simulated network timeouts longer than a 16-packet RMII burst.
    defparam dut.timer.MS=BOOT_ONLY ? 200 : 5000;
    defparam dut.loader.WATCHDOG=8000;
    // Independent passive receiver never acknowledges its first ARP. It
    // must retain that slot across later traffic and still admit media.
    reg [15:0] test_address=0;
    reg test_write=0;
    net_mmio stalled(.vsync(vs),.clk(dut.clk),.reset(dut.reset),.eth_clk(dut.eth_clk),
        .eth_reset(dut.eth_reset),.link(dut.link),.full100(dut.full100),
        .crs(crs),.rxerr(1'b0),.rxd(rxd),.write(test_write),.wdata(32'd42),.address(test_address));

    integer prompt_line = 0;
    function [15:0] screen_cell;
        input integer row, col;
        reg [31:0] word_data;
        begin
            word_data = dut.screen.inspect_word(row * 64 + col / 2);
            screen_cell = col % 2 ? word_data[31:16] : word_data[15:0];
        end
    endfunction
    function integer length;
        input [8*80-1:0] s;
        begin
            length = 0;
            while (s != 0) begin length = length + 1; s = s >> 8; end
        end
    endfunction
    task expect_text;
        input integer row, col, style;
        input [8*80-1:0] s;
        integer i, n;
        reg [15:0] want;
        begin
            n = length(s);
            for (i = 0; i < n; i = i + 1) begin
                want = (style << 8) | (8'hff & (s >> (8*(n-1-i))));
                if (screen_cell(row, col+i) !== want)
                    $fatal(1, "cell row=%0d col=%0d got=%h expected=%h pc=%h",
                           row, col+i, screen_cell(row,col+i), want, dut.pc);
            end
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
                default: scan = 0;
            endcase
        end
    endfunction
    task type_text;
        input [8*80-1:0] s;
        integer i;
        reg [7:0] code;
        begin
            for (i = length(s)-1; i >= 0; i = i-1) begin
                code = scan(s >> (8*i));
                if (!code) $fatal(1,"unsupported test key");
                keys.kbd_sendcode(code);
            end
        end
    endtask
    task await_prompt;
        integer first_expected;
        begin
            first_expected = prompt_line >= 29 ? (prompt_line-28) %127 : 0;
            wait(dut.screen.cursor === (16'h8000 + (prompt_line %127)*128 + 3)
                 && dut.screen.first_row === first_expected[6:0]);
            @(negedge dut.clk);
            expect_text(prompt_line %127, 1, 1, "> ");
        end
    endtask
    task page_key;
        input [7:0] code;
        begin
            keys.kbd_sendcode(8'he0); keys.kbd_sendcode(code);
            keys.kbd_sendcode(8'he0); keys.kbd_sendcode(8'hf0); keys.kbd_sendcode(code);
        end
    endtask
    task enter;
        input integer result_lines;
        begin
            keys.kbd_sendcode(8'h5a);
            prompt_line = prompt_line + 1 + result_lines;
            await_prompt;
        end
    endtask
    task command;
        input [8*80-1:0] cmd, reply;
        input integer style;
        begin
            type_text(cmd);
            enter(1);
            expect_text((prompt_line-1) %127, 1, style, reply);
        end
    endtask

    reg [31:0] sampled_seconds;
    always @(posedge dut.clk)
        if (!dut.reset && dut.cpu.mem_load && dut.address == 32'h00400000)
            sampled_seconds <= dut.seconds;
    integer previous_seconds = -1;
    task test_time;
        reg [8*80-1:0] text_value;
        begin
            type_text("time"); enter(1);
            $sformat(text_value, "Uptime: %0d s", sampled_seconds);
            expect_text((prompt_line-1) %127, 1, 2, text_value);
            if ($signed(sampled_seconds) <= previous_seconds) $fatal(1,"timer not advancing");
            previous_seconds = sampled_seconds;
        end
    endtask

    // Sample the actual VGA pins after the two scanout pipeline stages.
    reg [9:0] x_d, x_q, y_d, y_q;
    reg visible_d, visible_q;
    always @(posedge dut.clk) begin
        x_d <= dut.x; x_q <= x_d;
        y_d <= dut.y; y_q <= y_d;
        visible_d <= dut.valid; visible_q <= visible_d;
    end
    task verify_media;
        input [7:0] seed;
        integer count;
        reg [7:0] sample;
        reg [11:0] expected;
        begin
            count=0;
            wait(visible_q && x_q==0 && y_q==0);
            while (count<640*480) begin
                @(negedge dut.clk);
                if (visible_q) begin
                    sample=((y_q>>2)*160+(x_q>>2))^seed;
                    expected={sample[7:5],sample[7],sample[4:2],sample[4],sample[1:0],sample[1:0]};
                    if ({r,g,b}!==expected || count!=y_q*640+x_q)
                        $fatal(1,"media pixel %0d,%0d got=%h want=%h",x_q,y_q,{r,g,b},expected);
                    count=count+1;
                end
            end
        end
    endtask
    task capture_frame;
        input [8*64-1:0] filename;
        integer fp, pixels, covered, addr;
        reg [5:0] index;
        reg [8:0] title_row;
        reg [11:0] expected;
        begin
            fp = $fopen(filename, "w");
            if (!fp) $fatal(1,"cannot create VGA capture");
            pixels = 0; covered = 0;
            title_row = 9'h018; // glyph 't', fifth row, least-significant bit at left
            wait(visible_q && x_q == 0 && y_q == 0);
            while (pixels < 640*480) begin
                @(negedge dut.clk);
                if (visible_q) begin
                    if (x_q != pixels % 640 || y_q != pixels / 640)
                        $fatal(1,"scanout order at pixel %0d",pixels);
                    if (y_q == 4 && x_q >= 14 && x_q < 23 &&
                        filename!="desktop_rgb.hex" && filename!="files_rgb.hex" && filename!="garden_rgb.hex") begin
                        expected = title_row[x_q-14] ? 12'heff : 12'h245;
                        if ({r,g,b} !== expected) $fatal(1,"title glyph pixel %0d",x_q);
                    end
                    if (filename=="desktop_rgb.hex" && x_q>=354 && x_q<610 && y_q>=192 && y_q<448) begin
                        addr=dut.screen.sprite_map[((y_q-192)>>5)*8+((x_q-354)>>5)]*1024+
                             ((y_q-192)%32)*32+((x_q-354)%32);
                        case (addr>>14)
                            0: index=dut.screen.mascot[addr];
                            1: index=dut.screen.mascot1[addr-16384];
                            default: index=dut.screen.mascot2[addr-32768];
                        endcase
                        if (index!==0) begin
                            if ({r,g,b}!==dut.screen.fur[index]) $fatal(1,"mascot alignment %0d %0d",x_q,y_q);
                            covered=covered+1;
                        end else if (dut.screen.opaque_q) $fatal(1,"transparent pixel covered");
                    end else if (dut.screen.opaque_q) $fatal(1,"mascot leaked outside desktop");
                    if ((^{r,g,b}) === 1'bx) $fatal(1,"undefined active pixel");
                    if ({hs,vs} !== 2'b11) $fatal(1,"sync during active pixel");
                    $fdisplay(fp,"%03x",{r,g,b});
                    pixels = pixels+1;
                end
            end
            if (filename=="desktop_rgb.hex" && covered<30000) $fatal(1,"missing wallpaper");
            $fclose(fp);
        end
    endtask

    task trace_tests;
        integer j,stalls,flushes,fwds;
        reg [255:0] t;
        begin
            command("trace","No trace",3);
            type_text("trace demo"); keys.kbd_sendcode('h5a);
            wait(dut.screen.cursor===16'hc000);
            expect_text(0,2,1,"ROM DEMO");
            expect_text(20,36,3,"Load-use");
            stalls=0; flushes=0; fwds=0;
            for (j=0;j<dut.history.count;j=j+1) begin
                t=dut.history.samples[j];
                if (t[80]) begin
                    stalls=stalls+1;
                    if (t[102:96]!==7'h33 || !t[86] || t[47:32]!==dut.history.samples[j+1][47:32] ||
                        dut.history.samples[j+1][63]!==0 || dut.history.samples[j+1][83]!==1)
                        $fatal(1,"load interlock or WB bypass trace");
                end
                if (t[81]) begin
                    flushes=flushes+1;
                    if (dut.history.samples[j+1][47]!==0 || dut.history.samples[j+1][31]!==0)
                        $fatal(1,"redirect bubbles");
                end
                if (|t[85:82]) fwds=fwds+1;
            end
            if (stalls!=1 || !flushes || fwds<3) $fatal(1,"trace events %d %d %d",stalls,flushes,fwds);
            capture_frame("trace_rgb.hex");
            type_text("n"); repeat (100000) @(posedge dut.clk);
            expect_text(20,36,3,"Taken");
            type_text("p"); repeat (100000) @(posedge dut.clk);
            expect_text(20,36,3,"Load-use");
            page_key(8'h74); repeat (100000) @(posedge dut.clk);
            expect_text(20,17,2,"WB");
            type_text(" "); repeat (100000) @(posedge dut.clk);
            type_text("q"); repeat (80000) @(posedge dut.clk);
            expect_text(0,60,9," PLAY ");
            keys.kbd_sendcode('h76); prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,3,0,"trace demo");
            command("trace clear","Trace cleared",2);
            command("trace first","App trace: first",2);
            command("trace last","App trace: last",2);
            $display("PASS M12 load interlock, bypass, redirect, navigation, replay and restore");
        end
    endtask

    task performance_tests;
        integer row, col, baseline;
        reg [15:0] ch;
        begin
            // An unconnected PHY releases the TX slot without sending bytes.
            @(negedge dut.clk); test_address=12; test_write=1;
            @(negedge dut.clk); test_address=16;
            @(negedge dut.clk); test_write=0;
            repeat (16) @(posedge dut.clk);
            if (stalled.busy!==0 || stalled.tx_bytes!==0) $fatal(1,"aborted TX counted");
            type_text("bench"); enter(9);
            for (row=prompt_line-8;row<prompt_line-1;row=row+1) begin
                for (col=1;col<66;col=col+1) begin
                    ch=screen_cell(row,col);
                    $write("%c",ch[7:0]);
                end
                $display("");
                expect_text(row,61,2,"PASS");
            end
            expect_text(prompt_line-1,1,1,"Scheduling saved ");
            expect_text(prompt_line-1,18,2,"32");
            type_text("bench pipe"); enter(4);
            expect_text(prompt_line-1,18,2,"32");
            type_text("top"); keys.kbd_sendcode('h5a);
            wait(dut.screen.cursor===16'hc000);
            expect_text(0,2,1,"CPU    RV32I");
            expect_text(7,2,0,"Retire/cycle");
            expect_text(127,43,4,"Performance    LIVE");
            if (!(dut.counters.first[0]>0 && dut.counters.first[1]>0 &&
                dut.counters.first[3]>=dut.counters.first[4] &&
                dut.counters.first[5]>=dut.counters.first[4] &&
                dut.counters.first[6]>0 && dut.counters.first[7]>0))
                $fatal(1,"invalid CPU events");
            baseline=dut.counters.first[0];
            wait (dut.counters.first[0]!=baseline);
            if (dut.counters.first[0]-baseline<2495000) $fatal(1,"refresh too early");
            repeat (200000) @(posedge dut.clk);
            expect_text(2,28,2,"500");
            capture_frame("top_rgb.hex");
            type_text("t"); repeat (8000) @(posedge dut.clk);
            expect_text(25,2,3,"Network test needs");
            type_text(" "); repeat (8000) @(posedge dut.clk);
            expect_text(127,43,4,"Performance    PAUSED");
            baseline=dut.counters.first[0];
            type_text(" "); repeat (8000) @(posedge dut.clk);
            expect_text(127,43,4,"Performance    LIVE");
            type_text("r"); repeat (8000) @(posedge dut.clk);
            expect_text(127,43,4,"Performance    LIVE");
            if (!(dut.counters.first[0]>baseline)) $fatal(1,"sample reset");
            keys.kbd_sendcode('h76);
            prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-2,1,1,"Scheduling saved ");
            $display("PASS M8 kernels, scheduling, 500 ms refresh, offline TX, pause, reset and restore");
        end
    endtask

    task device_tests;
        reg [7:0] seen;
        integer k;
        begin
            if (led!==1 || an!==255) $fatal(1,"bad board reset");
            sw=16'ha5a4;
            command("sw","SW ",1); expect_text(prompt_line-1,4,2,"A5A4");
            command("led 5a5a","LED ",1);
            if (led!==16'h5a5a) $fatal(1,"LED pins");
            command("led fffff","Usage: led",3);
            if (led!==16'h5a5a) $fatal(1,"LED overflow");
            command("seg deadbeef 81","SEG ",1);
            seen=0;
            repeat(2000) begin
                @(negedge dut.clk);
                if (an!=255) begin
                    for (k=0;k<8;k=k+1) if (!an[k]) begin
                        seen[k]=1;
                        if (an!==~(8'b1<<k) || dp!==(k!=0 && k!=7))
                            $fatal(1,"multiplex or decimal point");
                        case(k)
                            0: if (seg!==7'h0e) $fatal(1,"F");
                            1,2,6: if (seg!==7'h06) $fatal(1,"E");
                            3: if (seg!==7'h03) $fatal(1,"B");
                            4,7: if (seg!==7'h21) $fatal(1,"D");
                            5: if (seg!==7'h08) $fatal(1,"A");
                        endcase
                    end
                end
            end
            if (seen!==255) $fatal(1,"missing digits");
            command("seg off","SEG ",1);
            if (an!==255) $fatal(1,"display off");
            buttons=31; repeat(350) @(posedge dut.clk);
            buttons=0; repeat(1500) @(posedge dut.clk);
            if (dut.panel.pressed!==0) $fatal(1,"button bounce");
            buttons=10; repeat(1500) @(posedge dut.clk);
            buttons=0; repeat(1500) @(posedge dut.clk);
            command("btn","BTN ",1);
            expect_text(prompt_line-1,5,2,"00"); expect_text(prompt_line-1,13,2,"0A");
            command("btn clear","BTN ",1);
            if (dut.panel.pressed!==0) $fatal(1,"clear button hit");
            type_text("io watch"); keys.kbd_sendcode('h5a);
            wait(dut.screen.cursor===16'hc000);
            buttons=18; type_text("m");
            repeat(30000) @(posedge dut.clk);
            if (led!==sw || dut.panel.digits!==32'h1212a5a4 || dut.panel.mask!==255)
                $fatal(1,"mirror held keys and switches");
            expect_text(23,3,1,"MIRROR ON");
            capture_frame("io_rgb.hex");
            buttons=0; sw=0; repeat(20000) @(posedge dut.clk);
            if (led!==0 || dut.panel.digits!==32'h12000000) $fatal(1,"sticky keys");
            type_text("c"); repeat(12000) @(posedge dut.clk);
            if (dut.panel.digits!==0) $fatal(1,"clear hits in watch");
            keys.kbd_sendcode('h76); prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,3,0,"io watch");
            $display("PASS M10 switch and LED pins, all eight digits, dots, debounce, hits and watch");
        end
    endtask

    task boot_reset;
        input auto_en;
        begin
            peer.online=0;
            sw={auto_en,1'b1};
            repeat (15) @(posedge dut.clk);
            sw={auto_en,1'b0};
            wait(dut.screen.cursor==0);
            prompt_line=0;
            await_prompt;
            peer.online=1;
            peer.arp_reply;
            peer.answer(1);
            peer.answer(3);
            if (!auto_en) repeat (3500) @(posedge dut.clk);
        end
    endtask
    task garden_tests;
        integer move, j, occupied;
        reg [15:0] value;
        begin
            expect_text(15,34,'h17,"2048");
            type_text("8");
            wait(!dut.screen.show_mascot);
            repeat(100000) @(posedge dut.clk);
            if (dut.screen.playing) $fatal(1,"animation leaked into game");
            expect_text(127,3,'h14,"MYOS   /   TILE GARDEN");
            expect_text(19,48,'h1d,"D-PAD   Move");
            for (move=0;move<8;move=move+1) begin
                buttons=2<<(move%4);
                repeat(70000) @(posedge dut.clk);
                buttons=0;
                repeat(5000) @(posedge dut.clk);
            end
            occupied=0;
            for (j=0;j<16;j=j+1) begin
                value=screen_cell(3+6*(j/4),4+10*(j%4));
                if (value[15:12]!=2) occupied=occupied+1;
            end
            if (occupied<3 || occupied>10) $fatal(1,"D-pad tile count %d",occupied);
            capture_frame("garden_rgb.hex");
            keys.kbd_sendcode('h76);
            wait(dut.screen.show_mascot);
            expect_text(15,34,'h41,"2048");
            $display("PASS Tile Garden: desktop 8, direction pins, VGA, return");
        end
    endtask
    task desktop_tests;
        begin
            boot_reset(0);
            type_text("desktop"); keys.kbd_sendcode('h5a);
            wait(dut.screen.cursor===16'hc000);
            expect_text(127,12,'h17,"Desktop");
            expect_text(8,6,'h41,"Files");
            capture_frame("desktop_rgb.hex");
`ifdef DUSK_PREVIEW
            $writememh("home_cells.hex",dut.screen.cells);
            $writememh("home_history.hex",dut.screen.history);
`endif
            type_text("w"); repeat(18000) @(posedge dut.clk);
            if (!dut.screen.paused) $fatal(1,"desktop pause");
            type_text("w"); repeat(18000) @(posedge dut.clk);
            if (dut.screen.paused) $fatal(1,"desktop play");
            type_text("g");
            repeat(440000) @(posedge dut.clk);
            if (!dut.screen.playing) $fatal(1,"G did not start animation");
            garden_tests;
`ifdef GARDEN_ONLY
            $finish;
`endif
            page_key('h72); page_key('h74); repeat(18000) @(posedge dut.clk);
            expect_text(8,6,'h41,"Files");
            page_key('h74); repeat(18000) @(posedge dut.clk);
            expect_text(8,19,'h41,"Terminal");
            type_text("f");
            peer.file_rpc(72,5,63,{32'd0,"/"},{32'd7,"/",8'd10,"media/",8'd10,"notes/",8'd10,"src/",8'd10,"demo.cpp",8'd10,"flower.png",8'd10,"hello.txt",8'd10,"wave.gif"});
            repeat(200000) @(posedge dut.clk);
            expect_text(6,9,'h41,"media");
            expect_text(7,9,'h27,"notes");
            capture_frame("files_rgb.hex");
            page_key('h72); keys.kbd_sendcode('h5a);
            peer.file_rpc(72,10,18,{32'd0,"/notes"},{32'd1,"/notes",8'd10,"abc.txt"});
            repeat(200000) @(posedge dut.clk);
            expect_text(6,9,'h41,"abc.txt");
            keys.kbd_sendcode('h5a);
            peer.file_rpc(19,14,26,"/notes/abc.txt",{192'd0,"hi"});
            wait(dut.screen.cursor===16'h8001);
            repeat(30000) @(posedge dut.clk);
            expect_text(0,1,0,"hi");
            keys.kbd_sendcode('h76);
            peer.file_rpc(72,10,18,{32'd0,"/notes"},{32'd1,"/notes",8'd10,"abc.txt"});
            repeat(200000) @(posedge dut.clk);
            keys.kbd_sendcode('h66);
            peer.file_rpc(72,5,63,{32'd0,"/"},{32'd7,"/",8'd10,"media/",8'd10,"notes/",8'd10,"src/",8'd10,"demo.cpp",8'd10,"flower.png",8'd10,"hello.txt",8'd10,"wave.gif"});
            repeat(200000) @(posedge dut.clk);
            expect_text(6,9,'h41,"media");
            keys.kbd_sendcode('h76);
            repeat(180000) @(posedge dut.clk);
            expect_text(127,12,'h17,"Desktop");
            keys.kbd_sendcode('h76);
            prompt_line=1; await_prompt;
            expect_text(127,1,4,"terminal");
            expect_text(0,3,0,"desktop");
            $display("PASS M13 desktop, directory RPC, editor round trip, parent and terminal restore");
            peer.online=0; sw=1; repeat(15) @(posedge dut.clk);
            wait(dut.screen.cursor==0); prompt_line=0;
        end
    endtask
    task after_app;
        input integer lines,why;
        begin
            wait(dut.running);
            wait(!dut.cpu_reset && dut.pc==32'h10000);
            $display("M6 PC=%h start at %t",dut.pc,$time);
            wait(!dut.running);
            if (dut.loader.reason!==why || dut.loader.valid || dut.loader.automatic_boot)
                $fatal(1,"bad app return reason %d",dut.loader.reason);
            // App output appends at the live prompt without cold clearing VGA.
            prompt_line=prompt_line+lines;
            await_prompt;
            $display("M6 ROM return reason=%d PC=%h",why,dut.pc);
        end
    endtask
    task start_boot;
        input integer slot;
        begin
            peer.file_rpc(68,4,4,"demo",32'd901);
            peer.app_manifest(slot,65,32'd901,4);
            peer.app_parts(slot,0);
        end
    endtask
    reg saw_stack=0;
    always @(posedge dut.clk) if (dut.running && !dut.cpu_reset) begin
        if (dut.cpu.myregfile.regs[2]==32'h118000) saw_stack<=1;
        if (dut.ram_write || dut.screen_write || dut.net_write || dut.code_write ||
            dut.first_write || dut.cursor_write || dut.key_pop)
            $fatal(1,"app modified resident state");
    end
    task boot_tests;
        begin
            boot_reset(0);
            sw=16'h6a54; buttons=17;
            type_text("netboot panel"); enter(0);
            peer.file_rpc(68,5,4,"panel",32'd906);
            peer.app_manifest(6,65,32'd906,4);
            peer.app_parts(6,0);
            after_app(2,1);
            expect_text(prompt_line-2,1,2,"Panel done");
            expect_text(prompt_line-1,1,2,"Exit 0");
            if (led!==16'h6a54 || dut.panel.digits!==32'h00116a54 ||
                dut.panel.mask!==16'h28ff) $fatal(1,"application I/O result");
            buttons=0;
            $display("PASS M10 C++ SDK and retained board outputs after return");
            boot_reset(0);
            type_text("new greet"); enter(0);
            peer.file_rpc(70,5,22,"greet","Created /src/greet.cpp");
            prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,1,2,"Created /src/greet.cpp");
            type_text("apps"); enter(0);
            peer.file_rpc(69,0,29,0,{192'd0,"greet"});
            prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,1,2,"greet");
            type_text("netboot gr");
            fork
                keys.kbd_sendcode('h0d);
                peer.file_rpc(71,2,4,"gr",{"eet",8'd10});
            join
            repeat (9000) @(posedge dut.clk);
            expect_text(prompt_line,3,0,"netboot greet");
            enter(0);
            peer.file_rpc(68,5,4,"greet",32'd905);
            peer.app_manifest(5,65,32'd905,4);
            peer.app_parts(5,0);
            after_app(2,1);
            expect_text(prompt_line-2,1,2,"Hello from greet");
            expect_text(prompt_line-1,1,2,"Exit 0");
            $display("PASS M9 new, apps, completion and netboot of a custom C++ main");
            boot_reset(0);
            type_text("build demo"); enter(0);
            peer.file_rpc(64,4,4,"demo",32'd900);
            peer.app_manifest(0,65,32'd900,4);
            prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,1,2,"Built  image ");
            type_text("load demo"); enter(0);
            peer.app_manifest(0,66,"demo",4);
            peer.app_parts(0,1);
            prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,1,3,"Image offset or CRC error");
            if (dut.loader.valid || dut.loading) $fatal(1,"corrupt image admitted");
            $display("PASS M6 rejected corrupt app after BRAM readback");
            type_text("load demo"); enter(0);
            peer.app_manifest(0,66,"demo",4);
            peer.app_parts(0,0);
            prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,1,2,"Loaded, CRC OK");
            peer.online=0;
            wait(!dut.link);
            command("run ok","Load this target first",3);
            type_text("run demo"); keys.kbd_sendcode('h5a);
            prompt_line=prompt_line+1;
            after_app(2,1);
            if (!saw_stack || dut.loader.exit_code!==0) $fatal(1,"application stack/exit");
            expect_text(prompt_line-2,1,2,"fib(12) = 144");
            expect_text(prompt_line-1,1,2,"Exit 0");
            command("hello","Hello World!",2);
            $display("PASS M6 unplugged run demo, independent stack and ROM recovery");

            boot_reset(1);
            start_boot(0);
            after_app(2,1);
            expect_text(prompt_line-2,1,2,"fib(12) = 144");
            $display("PASS M6 SW1 automatic boot once");
            boot_reset(0);
            type_text("cd src"); enter(0);
            peer.file_rpc(16,4,4,"/src","/src");
            prompt_line=prompt_line+1; await_prompt;
            type_text("ask one"); enter(0);
            peer.file_rpc(48,8,4,{"/src",8'd0,"one"},32'd121);
            peer.file_rpc(51,7,4,{32'd121,16'd0,8'd3},{8'd1,"YES"});
            prompt_line=prompt_line+1; await_prompt;
            type_text("fib 12");
            keys.kbd_sendcode('h14); type_text("ax");
            keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
            type_text("netboot ok"); enter(0);
            peer.file_rpc(68,2,4,"ok",32'd902);
            peer.app_manifest(1,65,32'd902,4);
            peer.app_parts(1,0);
            after_app(2,1);
            expect_text(prompt_line-2,1,2,"OK");
            expect_text(prompt_line-1,1,2,"Exit 7");
            expect_text(3,1,2,"YES");
            page_key('h75); repeat(4000) @(posedge dut.clk);
            expect_text(prompt_line,3,0,"netboot ok");
            page_key('h72);
            keys.kbd_sendcode('h14); type_text("v");
            keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
            enter(1); expect_text(prompt_line-1,1,2,"144");
            command("pwd","/src",2);
            type_text("ask two"); enter(0);
            // No intervening ARP/HELLO. Next RPC still uses session 42.
            peer.file_rpc(48,8,4,{"/src",8'd0,"two"},32'd122);
            peer.file_rpc(51,7,3,{32'd122,16'd0,8'd3},{8'd1,"OK"});
            prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,1,2,"OK");
            $display("PASS app resume: scrollback, history, clipboard, cwd, ASK session");
            boot_reset(0);
            command("trace first","App trace: first",2);
            type_text("netboot loop"); enter(0);
            peer.file_rpc(68,4,4,"loop",32'd903);
            peer.app_manifest(2,65,32'd903,4);
            peer.app_parts(2,0);
            after_app(1,2);
            expect_text(prompt_line-1,1,3,"App watchdog");
            if (dut.history.count!==256 || !dut.history.app || dut.history.cycles!==256 ||
                dut.history.samples[0][79:0]!==80'hc000 ||
                dut.history.samples[1][31:0]!==32'hc000c001)
                $fatal(1,"app first window: count=%d cycles=%d first IF=%h",
                       dut.history.count,dut.history.cycles,dut.history.samples[0][15:0]);
            type_text("desktop"); keys.kbd_sendcode('h5a);
            wait(dut.screen.show_mascot);
            type_text("4"); wait(!dut.screen.show_mascot);
            wait(dut.screen.cursor===16'hc000);
            expect_text(0,2,1,"APP FIRST");
            if (dut.history.cycles!==256) $fatal(1,"desktop overwrote trace");
            keys.kbd_sendcode('h76); wait(dut.screen.show_mascot);
            keys.kbd_sendcode('h76); prompt_line=prompt_line+1; await_prompt;
            $display("PASS M12/M13 desktop opens retained first window without overwriting it");
            boot_reset(0);
            type_text("netboot loop"); enter(0);
            peer.file_rpc(68,4,4,"loop",32'd903);
            peer.app_manifest(2,65,32'd903,4);
            peer.app_parts(2,0);
            after_app(1,2);
            if (dut.history.count!==256 || !dut.history.app || dut.history.cycles<7900 ||
                dut.history.head!==dut.history.cycles[7:0]) $fatal(1,"app trace wrap");
            type_text("trace"); keys.kbd_sendcode('h5a);
            wait(dut.screen.cursor===16'hc000);
            expect_text(0,2,1,"APP LAST");
            page_key(8'h69); repeat(120000) @(posedge dut.clk);
            expect_text(0,28,2,"256");
            keys.kbd_sendcode('h76); prompt_line=prompt_line+1; await_prompt;
            $display("PASS M12 retained 256-cycle tail after watchdog");
            boot_reset(1);
            start_boot(3);
            after_app(1,3);
            expect_text(0,1,3,"App fetch fault");
            if (dut.history.samples[dut.history.count-1][15:0]!==16'h7fff)
                $fatal(1,"invalid application fetch shown as ROM code");
            boot_reset(1);
            start_boot(4);
            after_app(1,4);
            expect_text(0,1,3,"App memory fault");
            command("fib 10","55",2);
            $display("PASS M6 OK, watchdog, instruction and data isolation");
            boot_reset(0);
            type_text("load demo"); enter(0);
            peer.app_manifest(0,66,"demo",4);
            peer.capture;
            if (peer.frame[47]!==67) $fatal(1,"no chunk request");
            peer.online=0;
            prompt_line=prompt_line+1; await_prompt;
            expect_text(prompt_line-1,1,3,"Link down");
            command("run demo","Load this target first",3);
            $display("PASS M6 link loss during download invalidates the image");
            if (BOOT_ONLY) begin
                // The link comes up but no host responds to the ARP probes.
                sw=3; repeat (15) @(posedge dut.clk); sw=2;
                wait(dut.screen.cursor==0);
                peer.online=1;
                prompt_line=1;
                await_prompt;
                expect_text(0,1,3,"Boot timeout");
                command("fib 10","55",2);
                $display("PASS M6 unattended boot timeout leaves ROM usable");
            end
        end
    endtask

    integer i;
    initial begin
        #400;
        desktop_tests;
        if (!BOOT_ONLY) begin
        #400 sw = 0;
        await_prompt;
        expect_text(127,1,4,"terminal ");
        keys.kbd_sendcode(8'h66); // empty-line backspace preserves the prompt
        type_text("hellx");
        keys.kbd_sendcode(8'h66);
        type_text("o");
        keys.kbd_sendcode(8'hf0); keys.kbd_sendcode(8'h44); // break must not echo again
        enter(1);
        expect_text(0,3,0,"hello"); expect_text(1,1,2,"Hello World!");
        test_time;
        command("fib 10","55",2);
        type_text("help"); enter(18);
        expect_text((prompt_line-18)%127,1,1,"TERMINAL    Tab complete");
        expect_text((prompt_line-17)%127,1,0,"  hello      Greet");
        expect_text((prompt_line-16)%127,1,0,"  fib N      Fibonacci");
        capture_frame("terminal_rgb.hex");
        command("help extra","Usage: help",3);
        command("help calc","calc EXPR",2);
        command("calc 9-6-3","0",2);
        type_text("calc 6"); keys.kbd_sendcode('h12); type_text("8");
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h12); type_text("7");
        enter(1);
        expect_text(prompt_line-1,1,2,"42");
        type_text("hell"); keys.kbd_sendcode('h0d);
        repeat (30000) @(posedge dut.clk);
        expect_text(prompt_line,3,0,"hello ");
        enter(1);
        expect_text(prompt_line-1,1,2,"Hello World!");
        command("theme amber","Theme amber",2);
        if (dut.screen.theme!==1) $fatal(1,"theme register");
        command("theme dark","Theme dark",2);
        $display("PASS M7 calculator, help, Tab, palette");
        trace_tests;
        device_tests;
        performance_tests;
        $display("PASS keyboard editing, hello, time, fib 10, VGA frame and glyph");
        test_time;
        command("fib 0","0",2); command("fib 1","1",2);
        command("  fib  47  ","2971215073",2);
        command("fib 48","Usage: fib n (0..47)",3);
        command("fib -1","Usage: fib n (0..47)",3);
        command("fib","Usage: fib n (0..47)",3);
        command("xyz","Unknown Command",3);
        // Queue the second command while the CPU is still printing the first reply.
        type_text("hello"); keys.kbd_sendcode(8'h5a);
        type_text("fib 2"); keys.kbd_sendcode(8'h5a);
        prompt_line = prompt_line + 4;
        await_prompt;
        expect_text((prompt_line-3)%127,1,2,"Hello World!");
        expect_text((prompt_line-1)%127,1,2,"1");
        for (i=0;i<66;i=i+1) keys.kbd_sendcode(scan("x"));
        wait(dut.screen.cursor == (16'h8000 + ((prompt_line+1)%127)*128 + 1));
        keys.kbd_sendcode(8'h66);
        wait(dut.screen.cursor == (16'h8000 + (prompt_line%127)*128 + 68));
        expect_text(prompt_line%127,67,0,"x ");
        enter(1); expect_text((prompt_line-1)%127,1,3,"Unknown Command");
        for (i=0;i<33;i=i+1) enter(0);
        command("hello","Hello World!",2);
        expect_text(prompt_line%127,3,0,"    ");
        expect_text(127,1,4,"terminal ");
        // 127 accepted characters occupy 66 cells on this row and 61 on the next.
        for (i=0;i<130;i=i+1) keys.kbd_sendcode(scan("x"));
        wait(!dut.keyboard.scan_ready && !dut.key_ready);
        repeat (3000) @(posedge dut.clk);
        if (dut.key_drops!==0) $fatal(1,"dropped keyboard events: %d",dut.key_drops);
        if (dut.screen.cursor !== (16'h8000 + ((prompt_line+1)%127)*128 + 62))
            $fatal(1,"command buffer boundary: cursor=%h line=%0d",dut.screen.cursor,prompt_line);
        expect_text((prompt_line+1)%127,61,0,"x ");
        prompt_line = prompt_line + 1;
        enter(1); expect_text((prompt_line-1)%127,1,3,"Unknown Command");
        // Place a known result at the oldest retained row after the ring wraps.
        command("hello","Hello World!",2);
        for (i=0; i<125; i=i+1) enter(0);
        type_text("he");
        page_key(8'h7d);
        wait(dut.screen.first_row == (prompt_line-28-29)%127 && dut.screen.cursor[14]);
        page_key(8'h7d); page_key(8'h7d); page_key(8'h7d); page_key(8'h7d);
        wait(dut.screen.first_row == (prompt_line-126)%127);
        expect_text((prompt_line-126)%127,1,2,"Hello World!");
        page_key(8'h7a);
        wait(dut.screen.first_row == (prompt_line-126+29)%127);
        type_text("llo"); enter(1);
        expect_text((prompt_line-1)%127,1,2,"Hello World!");
        page_key(8'h7d); page_key(8'h7a); page_key(8'h7a);
        await_prompt;
        sw = 1; repeat (12) @(posedge dut.clk); sw = 0;
        prompt_line = 0; await_prompt;
        expect_text(0,3,0,"    ");
        command("fib 10","55",2);
        // Copy an output with the synchronous CPU readback port.
        keys.kbd_sendcode('h14); keys.kbd_sendcode('h12);
        page_key('h75);
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
        page_key('h69);
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h12);
        keys.kbd_sendcode('h14); type_text("c");
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
        keys.kbd_sendcode('h76);
        keys.kbd_sendcode('h14); type_text("v");
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
        repeat (30000) @(posedge dut.clk);
        expect_text(prompt_line,3,0,"55");
        keys.kbd_sendcode('h14); type_text("c");
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
        type_text("fib 12");
        // Hold both shifts, release one. Select backwards then use right Ctrl.
        keys.kbd_sendcode('h12); keys.kbd_sendcode('h59);
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h12);
        page_key('h6b); page_key('h6b);
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h59);
        repeat (3000) @(posedge dut.clk);
        expect_text(prompt_line,7,8,"12");
        keys.kbd_sendcode('h14); keys.kbd_sendcode('he0); keys.kbd_sendcode('h14);
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
        type_text("xv");
        keys.kbd_sendcode('he0); keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
        enter(1); expect_text(prompt_line-1,1,2,"144");
        $display("PASS clipboard, scrollback readback, modifiers and selection");
        peer.supported=0; peer.online=1;
        repeat (7000) @(posedge dut.clk);
        type_text("net status"); enter(3);
        expect_text(prompt_line-3,1,2,"unsupported link");
        peer.supported=1;
        peer.arp_reply;
        peer.answer(1);
        peer.answer(3);
        repeat (6000) @(posedge dut.clk);
        if (dut.network.errors!==1) $fatal(1,"MAC bad frame counter");
        type_text("net echo test"); enter(1);
        fork
            peer.answer(2);
            begin
                type_text("fi");
                keys.kbd_sendcode('h12); page_key('h6b);
                keys.kbd_sendcode('hf0); keys.kbd_sendcode('h12);
            end
        join
        prompt_line=prompt_line+3;
        wait(dut.screen.cursor==(16'h8000+prompt_line*128+4));
        expect_text(prompt_line,3,0,"f");
        expect_text(prompt_line,4,8,"i");
        keys.kbd_sendcode('h76);
        keys.kbd_sendcode('h14); type_text("c");
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
        await_prompt;
        if (!(dut.network.rx_bytes>0 && dut.network.tx_bytes>0)) $fatal(1,"MAC byte counters");
        expect_text(prompt_line-3,1,2,"Echo: test");
        expect_text(prompt_line-2,1,2,"OK 1  first 1  retries 0");
        peer.media(1);
        peer.media(0);
        repeat (1500) @(posedge dut.clk);
        if (dut.network.errors!==2 || dut.network.media_ready) $fatal(1,"media guard");
        // HELLO, challenge confirmation (STATUS) and ECHO all hit a full slot.
        if (stalled.drops!==3 || !stalled.ready || stalled.rx_length!==60 ||
            stalled.rx_ram[13]!==6 || !stalled.media_ready)
            $fatal(1,"busy RX slot overwritten or media not independent");
        type_text("net status"); enter(3);
        expect_text(prompt_line-1,1,2,"Media 1");
        command("pwd","/",2);
        type_text("edit x"); enter(0);
        peer.file_rpc(19,2,24,"/x",{32'd9,32'd0,128'd0});
        wait(dut.screen.cursor===16'h8001);
        type_text("hi");
        keys.kbd_sendcode('h14); type_text("s");
        keys.kbd_sendcode('hf0); keys.kbd_sendcode('h14);
        peer.file_rpc(21,24,4,{128'd0,16'd2,32'hd8932aac,"/x"},32'd17);
        peer.file_rpc(22,8,4,{32'd17,16'd0,"hi"},32'd17);
        peer.file_rpc(23,4,16,32'd17,128'd101);
        wait(dut.screen.history[63*32+23]===32'h04640465);
        repeat (1000) @(posedge dut.clk);
        expect_text(127,43,4,"Saved");
        expect_text(0,1,0,"hi");
        keys.kbd_sendcode('h76);
        await_prompt;
        expect_text(prompt_line-1,3,0,"edit x");
        type_text("cat x"); enter(0);
        peer.file_rpc(18,2,26,"/x",{32'd10,32'd0,128'd101,"hi"});
        prompt_line=prompt_line+1;
        await_prompt;
        expect_text(prompt_line-1,1,2,"hi");
        $display("PASS M3 edit, CRC, BEGIN/DATA/COMMIT, overlay restore and cat");
        type_text("ask fib"); enter(0);
        peer.file_rpc(48,5,4,{"/",8'd0,"fib"},32'd801);
        peer.file_rpc(51,7,1,{32'd801,16'd0,8'd3},8'd0);
        repeat (3000) @(posedge dut.clk);
        expect_text(127,43,4,"Thinking...");
        command("fib 10","55",2);
        peer.file_rpc(51,7,4,{32'd801,16'd0,8'd3},{8'd3,"Ans"});
        repeat (6000) @(posedge dut.clk);
        expect_text(prompt_line,1,2,"Ans");
        peer.file_rpc(51,7,5,{32'd801,16'd3,8'd3},{8'd2,"wer",8'd10});
        // Appending to a streamed row leaves the prompt address unchanged.
        repeat (6000) @(posedge dut.clk);
        prompt_line=prompt_line+1;
        await_prompt;
        expect_text(prompt_line-1,1,2,"Answer");
        type_text(" ");
        peer.file_rpc(51,7,14,{32'd801,16'd7,8'd3},{8'd1,"89 + 55 = 144"});
        prompt_line=prompt_line+1;
        await_prompt;
        expect_text(prompt_line-1,1,2,"89 + 55 = 144");
        type_text("ask edit"); enter(0);
        peer.file_rpc(48,6,4,{"/",8'd0,"edit"},32'd804);
        peer.file_rpc(51,7,7,{32'd804,16'd0,8'd3},{8'd4,"Edit x"});
        prompt_line=prompt_line+1;
        await_prompt;
        repeat (3000) @(posedge dut.clk);
        expect_text(127,43,4,"Y: apply  N: discard");
        type_text("y");
        peer.file_rpc(53,4,1,32'd804,8'd1);
        repeat (3000) @(posedge dut.clk);
        expect_text(127,43,4,"Changes saved");
        type_text("askfile x"); enter(0);
        peer.file_rpc(49,2,8,"/x",{32'd802,16'd2,"/x"});
        prompt_line=prompt_line+1;
        await_prompt;
        expect_text(prompt_line-1,1,2,"Send to Codex: /x (2 bytes)?");
        type_text("y");
        peer.file_rpc(50,4,4,32'd802,32'd803);
        peer.file_rpc(51,7,3,{32'd803,16'd0,8'd3},{8'd1,"hi"});
        prompt_line=prompt_line+1;
        await_prompt;
        expect_text(prompt_line-1,1,2,"hi");
        $display("PASS M5 ASK, concurrent local fib, answer pages, file preview and confirmation");
        type_text("view x"); enter(0);
        peer.file_rpc(32,3,4,{8'd0,"/x"},32'd500);
        peer.file_rpc(33,10,8,{32'd500,32'd500,16'hffff},{8'd1,56'd0});
        peer.pixels(499,5,99); // delayed previous stream
        for (i=15;i>=0;i=i-1) if (i!=5) peer.pixels(500,i,37);
        peer.pixels(500,2,99); // duplicate must not overwrite the first copy
        peer.file_rpc(33,10,8,{32'd500,32'd500,16'h0020},{8'd1,56'd0});
        if (dut.mode!=0 || dut.network.frames.mask!=16'hffdf)
            $fatal(1,"incomplete image was shown or wrong mask");
        peer.pixels(500,5,37);
        wait(dut.mode==1);
        verify_media(37);
        if (dut.network.frames.shown!==1 || dut.network.frames.rejected!==2)
            $fatal(1,"unexpected image counters");
        fork
            keys.kbd_sendcode('h76);
            peer.answer(4);
        join
        wait(dut.mode==0);
        await_prompt;
        expect_text(prompt_line-1,3,0,"view x");
        $display("PASS M4 reordered still, stale and duplicate rejection, bitmap retry, 640x480 pin check");

        type_text("play 20 x"); enter(0);
        peer.file_rpc(32,3,4,{8'd20,"/x"},32'd700);
        peer.file_rpc(33,10,8,{32'd700,32'd700,16'hffff},{8'd1,56'd0});
        for(i=0;i<16;i=i+1) peer.pixels(700,i,12);
        wait(dut.network.frames.shown==1);
        fork
            verify_media(12);
            begin
                peer.file_rpc(33,10,8,{32'd700,32'd701,16'hffff},{8'd1,56'd0});
                for(i=0;i<15;i=i+1) peer.pixels(701,i,23);
                peer.file_rpc(33,10,8,{32'd700,32'd702,16'hffff},{8'd1,56'd0});
                peer.pixels(701,15,23);
                for(i=0;i<16;i=i+1) peer.pixels(702,i,34);
            end
        join
        wait(dut.network.frames.shown==2);
        peer.file_rpc(33,10,8,{32'd700,32'd703,16'hffff},64'h000000c800000000);
        verify_media(34);
        if (dut.network.frames.rejected!==1) $fatal(1,"stale video fragment");
        peer.online=0;
        wait(dut.mode==0);
        await_prompt;
        expect_text(prompt_line-1,3,0,"play 20 x");
        $display("PASS M4 video double buffer, dropped frame, stale fragment and link loss");
        type_text("net stats"); enter(5);
        expect_text((prompt_line+125)%127,1,2,"Frames 2  dropped 1  skipped by host 0");
        expect_text((prompt_line+126)%127,1,2,"Rejected 1  active ms ");
        type_text("bars"); enter(0);
        wait(dut.mode==2);
        wait(visible_q && x_q==0 && y_q==0);
        @(negedge dut.clk);
        if ({r,g,b}!==12'hf00) $fatal(1,"bars top left");
        wait(visible_q && x_q==639 && y_q==0);
        @(negedge dut.clk);
        if ({r,g,b}!==12'h0f0) $fatal(1,"bars top right");
        wait(visible_q && x_q==0 && y_q==479);
        @(negedge dut.clk);
        if ({r,g,b}!==12'h00f) $fatal(1,"bars bottom left");
        wait(visible_q && x_q==639 && y_q==479);
        @(negedge dut.clk);
        if ({r,g,b}!==12'hff0) $fatal(1,"bars bottom right");
        keys.kbd_sendcode('h76);
        wait(dut.mode==0);
        $display("PASS M4 offline bars and Esc");
        repeat (6000) @(posedge dut.clk);
        command("fib 10","55",2);
        $display("PASS PHY, bad FCS, ARP, L12N HELLO and ECHO over RMII, link loss");
        peer.online=1;
        peer.arp_reply; peer.answer(1); peer.answer(3);
        repeat (6000) @(posedge dut.clk);
        type_text("top"); keys.kbd_sendcode('h5a);
        wait(dut.screen.cursor===16'hc000);
        expect_text(17,19,2,"100M FULL");
        fork
            type_text("t");
            peer.answer(2);
        join
        peer.capture;
        if (peer.frame[47]!==2) $fatal(1,"dashboard failed to repeat echo");
        peer.online=0;
        wait(!dut.link);
        repeat (8000) @(posedge dut.clk);
        keys.kbd_sendcode('h76);
        prompt_line=prompt_line+4;
        await_prompt;
        expect_text((prompt_line-3)%127,1,2,"Link down");
        expect_text((prompt_line-2)%127,1,2,"OK 1 ");
        $display("PASS M8 dashboard network workload and disconnect report");
        keys.kbd_sendcode('h12); keys.kbd_sendcode('h14);
        keys.kbd_sendcode('he0); keys.kbd_sendcode('hf0);
        keys.ps2_data=0; #1000 keys.ps2_clk=0;
        #1000 keys.ps2_clk=1; keys.ps2_data=1;
        #3000000;
        keys.ps2_clk=0; #1000 keys.ps2_clk=1; // spurious clock while idle
        repeat (3) keys.kbd_sendcode('h1c);
        keys.kbd_sendframe('h1c,0,1,0);
        keys.kbd_sendframe('h1c,0,0,1);
        repeat (6000) @(posedge dut.clk);
        expect_text(prompt_line%127,3,0,"aaa");
        if (dut.screen.cursor[6:0]!=6) $fatal(1,"PS/2 recovery cursor");
        $display("PASS PS/2 partial frame, modifiers, idle clock, bad parity and stop");
        end
        boot_tests;
        $display("PASS lab12_top_test: timer, boundary arguments, unknown command, wrap, scroll and warm reset");
        $finish;
    end
    initial #850000000 $fatal(1,"timeout pc=%h cursor=%h line=%0d first=%0d",
                             dut.pc, dut.screen.cursor, prompt_line, dut.screen.first_row);
endmodule
