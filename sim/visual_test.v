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
