`timescale 1ns/1ps
// Accelerate blank frames by supplying only the last valid pixel.
module visual_test;
    reg clk=0,reset=1,skip=0,link=0,player=0,wave=0,token=0;
    reg [9:0] x=0,y=0;
    reg [7:0] pcm=128;
    always #5 clk=~clk;
    wire [11:0] rgb,plot;
    wire cover;
    wire [15:0] meter;
    vga_mmio screen(.clk(clk),.reset(reset),.valid(1'b1),.skip(skip),.link(link),
        .music_clk(clk),.music_active(1'b0),.music_write(1'b0),.music_addr(12'd0),
        .music_data(16'd0),.music_cursor(16'd0),.x(x),.y(y),.screen_write(1'b0),
        .first_write(1'b0),.cursor_write(1'b0),.theme_write(1'b0),.address(15'd0),
        .write_data(32'd0),.aligned(32'd0),.lanes(4'd0),.rgb(rgb),.read_pair());
    music_scope scope(.clk(clk),.reset(reset),.player(player),.wave(wave),
        .token(token),.pcm(pcm),.x(x),.y(y),.cover(cover),.color(plot),.meter(meter));

    wire [7:0] an;
    wire [6:0] seg;
    wire dp;
    board_io #(.MS(8)) panel(.clk(clk),.reset(reset),.player(player),.elapsed(16'h0123),
        .store(1'b0),.load(1'b0),.memop(3'd0),.address(32'd0),.wdata(32'd0),
        .millis(32'd0),.switches(16'd0),.buttons(5'd0),.allowed(),.rdata(),.leds(),
        .an(an),.seg(seg),.dp(dp));
    reg [3:0] digits;
    reg [6143:0] used;
    task reserve;
        input integer word_index;
        integer idx;
        begin
            idx=screen.packed_addr(word_index);
            if (idx>=6144 || used[idx]) $fatal(1,"VRAM collision at %d",word_index);
            used[idx]=1;
        end
    endtask
    integer i,j,fp;
    task capture;
        input [8*64-1:0] path;
        begin
            fp=$fopen(path,"w");
            if (!fp) $fatal(1,"file");
            for (i=0;i<=640*480;i=i+1) begin
                x=i%640; y=i/640;
                @(negedge clk);
                if (i) begin
                    if (^rgb===1'bx) $fatal(1,"undefined boot pixel");
                    $fdisplay(fp,"%03x",rgb);
                end
            end
            $fclose(fp);
        end
    endtask
    // Optional README preview. Sample every fourth frame at the real raster cadence.
`ifdef BOOT_PREVIEW
    reg [8*64-1:0] filename;
    integer frame_no;
`endif
    initial begin
        used=0;
        for (i=0;i<128;i=i+1) for(j=0;j<35;j=j+1) reserve(i*64+j);
        for (i=0;i<29;i=i+1) for(j=0;j<35;j=j+1)
            reserve(i*128+35+j+(j>=29?35:0));
        repeat(4) @(negedge clk);
        reset=0; y=160;
        for (i=0;i<4;i=i+1) begin
            x=256+32*i; @(negedge clk);
            if (screen.splash_addr[11:4]!==("MyOS" >> (24-8*i) & 8'hff))
                $fatal(1,"wrong title character");
        end
        x=639; y=479;
        repeat(24) @(negedge clk);
        capture("boot_start_rgb.hex");
        x=639; y=479; link=1;
        repeat(57) @(negedge clk);
        capture("boot_rgb.hex");
        if (screen.startup.frame!==83) $fatal(1,"progress");
        x=639; y=479;
        repeat(29) @(negedge clk);
        if (screen.splash!==0) $fatal(1,"timeout");
        reset=1; @(negedge clk); reset=0;
        if (!screen.splash) $fatal(1,"restart");
        skip=1; @(negedge clk); skip=0;
        if (screen.splash) $fatal(1,"skip");
        player=1; pcm=0;
        repeat(9000) begin token=~token; @(negedge clk); end
        if (meter!==16'hffff || scope.samples!==128 || scope.filled!==32) $fatal(1,"full");
        x=0; y=110; @(negedge clk);
        x=72; y=152; repeat(2) @(negedge clk);
        if (!cover || plot!==12'hfd7) $fatal(1,"bar");
        wave=1; x=0; y=110; @(negedge clk);
        x=72; y=220; repeat(3) @(negedge clk);
        if (!cover || plot!==12'h6fe) $fatal(1,"wave");
        // Change only the newest point. The first column must never
        // draw a connector from the opposite end of the ring.
        pcm=255;
        repeat(8) begin token=~token; @(negedge clk); end
        x=0; y=110; @(negedge clk);
        x=63; y=168; @(negedge clk);
        x=64; @(negedge clk); x=65; @(negedge clk);
        if (!cover || plot===12'h6fe) $fatal(1,"wave wrapped across screen");
        pcm=128;
        repeat(9000) begin token=~token; @(negedge clk); end
        if (meter!==0) $fatal(1,"silence");
        digits=0;
        repeat (80) begin
            @(negedge clk);
            case (an)
                8'hfe: if ({dp,seg}===8'hb0) digits[0]=1;
                8'hfd: if ({dp,seg}===8'ha4) digits[1]=1;
                8'hfb: if ({dp,seg}===8'h79) digits[2]=1;
                8'hf7: if ({dp,seg}===8'hc0) digits[3]=1;
                8'hff: ;
                default: $fatal(1,"unexpected digit");
            endcase
        end
        if (digits!==15) $fatal(1,"MM.SS digit scan");
        player=0; repeat(3) @(negedge clk);
        if (an!==8'hff) $fatal(1,"display not restored");
        if (cover || scope.samples || scope.filled) $fatal(1,"restore");
`ifdef BOOT_PREVIEW
        reset=1; link=0; @(negedge clk); reset=0;
        for (frame_no=0;frame_no<28;frame_no=frame_no+1) begin
            if (frame_no==14) link=1;
            $sformat(filename,"boot_%02d.hex",frame_no);
            capture(filename);
            x=639; y=479;
            repeat(3) @(negedge clk);
        end
        if (screen.splash) $fatal(1,"movie did not end");
`endif
        $display("PASS visual_test: 5495 unique words, boot, skip, peaks, waveform, release");
        $finish;
    end
endmodule

// With DUSK_PREVIEW, replay the launcher's text memory from lab12_top_test.
// Render one full scan per eight real frames at the board's 25 MHz rate.
module dusk_test;
    reg clk=0,reset=1,we=0,audio=0;
    reg [31:0] control=0;
    reg [9:0] x=0,y=0;
    always #5 clk=~clk;
    wire [11:0] rgb;
    vga_mmio screen(.clk(clk),.reset(reset),.valid(1'b1),.skip(1'b1),.link(1'b0),
        .music_clk(clk),.music_active(audio),.music_write(1'b0),.music_addr(12'd0),
        .music_data(16'd0),.music_cursor(16'd0),.x(x),.y(y),.screen_write(1'b0),
        .first_write(1'b0),.cursor_write(we),.theme_write(1'b0),.address(15'd0),
        .write_data(control),.aligned(32'd0),.lanes(4'd0),.rgb(rgb),.read_pair());

    task set_cursor;
        input [31:0] value;
        begin
            x=0; y=0; we=1; control=value;
            @(negedge clk);
            we=0; x=639; y=479;
        end
    endtask
    integer fp,n,i;
    task load_home;
        begin
            $readmemh("home_cells.hex",screen.cells);
            $readmemh("home_history.hex",screen.history);
        end
    endtask
    // Spot-check both dictionaries, the inset at the top and 3x scaling
    // without generating full frames during the normal regression.
    task check_tile;
        input integer px,py,offset,bank,field;
        reg [8:0] id;
        reg [11:0] expected;
        begin
            x=px; y=py;
            id=screen.reaction.tile_map[n*320+offset];
            expected=screen.reaction.tiles[bank*512+id][12*field +: 12];
            repeat(2) @(negedge clk);
            if ((^expected)===1'bx || screen.reaction_rgb!==expected ||
                screen.reaction_opaque!==(expected!=0) || screen.opaque_q)
                $fatal(1,"reaction pixel mismatch at %d,%d in frame %d",px,py,n);
        end
    endtask
    task scan;
        input integer period;
        begin
            for (i=0;i<=307200;i=i+1) begin
                x=i%640; y=i/640;
                @(negedge clk);
                if (i) begin
                    if ((^rgb)===1'bx) $fatal(1,"undefined pixel %d",i-1);
                    $fdisplay(fp,"%03x",rgb);
                end
            end
            x=639; y=479;
            repeat(period-1) @(negedge clk);
        end
    endtask
    initial begin
        repeat(3) @(negedge clk);
        reset=0;
        set_cursor(32'h1c000);
        repeat(8) @(negedge clk);
        if (screen.wallpaper.frame!==8) $fatal(1,"frame advance");
        set_cursor(32'h3c000);
        repeat(12) @(negedge clk);
        if (screen.wallpaper.frame!==8) $fatal(1,"paused");
        set_cursor(32'hc000);
        repeat(12) @(negedge clk);
        if (screen.wallpaper.frame!==8) $fatal(1,"outside home");
        audio=1;
        set_cursor(32'h1c000);
        repeat(12) @(negedge clk);
        if (screen.wallpaper.frame!==8) $fatal(1,"audio");
        audio=0;
        @(negedge clk);
        if (screen.wallpaper.frame!==9) $fatal(1,"resume");
`ifdef DUSK_PREVIEW
        load_home;
        fp=$fopen("dusk_rgb.hex","w");
        repeat(48) scan(8);
        $fclose(fp);
`endif
        set_cursor(32'h5c000);
        @(negedge clk);
        if (!screen.playing) $fatal(1,"reaction start");
        set_cursor(32'h7c000);
        @(negedge clk);
        if (screen.playing) $fatal(1,"reaction cancel");
        set_cursor(32'h7c000);
        @(negedge clk);
        audio=1;
        @(negedge clk);
        if (screen.playing) $fatal(1,"audio must cancel reaction");
        audio=0;
        set_cursor(32'h5c000);
        @(negedge clk);
`ifdef REACTION_PREVIEW
        load_home;
        fp=$fopen("reaction_rgb.hex","w");
`endif
        for (n=0;n<93;n=n+1) begin
            if (screen.playing!==1 || screen.reaction.frame!==n ||
                screen.reaction.base!==n*320) $fatal(1,"map index at frame %d",n);
`ifdef REACTION_PREVIEW
            scan(6);
`else
            check_tile(483,310,102,1,9);
            check_tile(522,409,251,0,14);
            x=639; y=479;
            repeat(6) @(negedge clk);
`endif
        end
        if (screen.playing!==0) $fatal(1,"failed to restore mascot");
`ifdef REACTION_PREVIEW
        scan(6);
        $fclose(fp);
`endif
        $display("PASS reaction: trigger, cancel, audio, 93 frames, auto return");
        $display("PASS dusk_test: pause, desktop isolation, audio and resume");
        $finish;
    end
endmodule
