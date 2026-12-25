`timescale 1ns/1ps
// Run with frame_rx and video_dma. The AXI slave applies independent stalls
// to AW, W, AR and R. Packet bytes mimic net_mmio's synchronous RAM.
module ddr_test;
    reg clk=0,ui=0,reset=1,calib=0,vsync=1,valid=0;
    always #20 clk=!clk;
    always #6.154 ui=!ui;
    reg [9:0] x=0,y=0;
    wire [11:0] rgb;
    wire ready,drained,fault,arm,store,active,full,front,wall,wall_page;
    wire [26:0] addr;
    reg [15:0] address=0;
    reg write=0,offer=0;
    reg [31:0] ctl=0;
    wire [31:0] status;
    reg [7:0] data;
    reg [7:0] packet[0:1345];
    wire [10:0] rd;
    wire pop,legacy;
    always @(posedge clk) data<=packet[rd];
    frame_rx #(.HAS_DDR(1)) rx(.clk(clk),.reset(reset),.vsync(vsync),
        .calibrated(ready),.drained(drained),.mem_fault(fault),.hd_arm(arm),
        .hd_addr(addr),.hd_write(store),.hd_visible(active),.hd_full(full),
        .wall_valid(wall),.wall_page(wall_page),.address(address),.write(write),
        .wdata(ctl),.read_data(status),.ready(offer),.size(11'd1346),.data(data),
        .rd_addr(rd),.pop(pop),.pixel_write(legacy),.front(front));
    wire [26:0] awaddr,araddr;
    wire [127:0] wdata;
    wire [7:0] arlen;
    wire wlast,awvalid,wvalid,arvalid;
    reg [127:0] rdata;
    reg [127:0] mem[0:262143];
    reg bvalid=0,rvalid=0,rlast=0;
    reg [15:0] cycles=0;
    wire awready=cycles[0],wready=cycles[1],arready=cycles[2];
    video_dma dut(.clk(clk),.ui(ui),.ui_reset(reset),.reset(reset),.calib(calib),
        .vsync(vsync),.valid(valid),.x(x),.y(y),.arm(arm),.store(store),
        .clip_slot(9'd0),.byte_addr(addr),.data(data),.active(active),.front(front),.full(full),
        .wall_valid(wall),.wall_page(wall_page),.rgb(rgb),.ready(ready),
        .drained(drained),.fault(fault),.awaddr(awaddr),.awvalid(awvalid),
        .awready(awready),.wdata(wdata),.wvalid(wvalid),.wready(wready),
        .wlast(wlast),.bvalid(bvalid),.bresp(2'd0),.araddr(araddr),.arlen(arlen),
        .arvalid(arvalid),.arready(arready),.rdata(rdata),.rvalid(rvalid),
        .rlast(rlast),.rresp(2'd0));
    integer wp,rp,left=0,beats=0;
    always @(posedge ui) begin
        cycles<=cycles+1;
        bvalid<=0; rvalid<=0; rlast<=0;
        if (awvalid && awready) begin
            if (|awaddr[10:0] || |awaddr[26:22]) $fatal(1,"bad write address");
            wp<=awaddr>>4; beats<=80;
        end
        if (wvalid && wready) begin
            if (!beats || wlast!==(beats==1)) $fatal(1,"write length");
            mem[wp]<=wdata; wp<=wp+1; beats<=beats-1; bvalid<=wlast;
        end
        if (arvalid && arready) begin
            if (left || araddr[11:0]+16*(arlen+1)>4096) $fatal(1,"read boundary");
            rp<=araddr>>4; left<=arlen+1;
        end
        if (left && cycles[1]) begin
            rvalid<=1; rdata<=mem[rp]; rp<=rp+1; left<=left-1; rlast<=left==1;
        end
    end
    task mmio;
        input [15:0] a;
        input [31:0] d;
        begin
            address=a; write=1; ctl=d; @(negedge clk); write=0;
        end
    endtask
    function [11:0] pattern;
        input integer slot,col;
        begin pattern=((slot*199+col*7)^12'habc)&4095; end
    endfunction
`ifdef WALL_PREVIEW
    reg [11:0] photo[0:307199];
    wire [11:0] desktop;
    integer out;
    reg cursor_we=0;
    vga_mmio screen(.clk(clk),.reset(reset),.valid(valid),.skip(1'b1),.link(1'b1),
        .music_clk(clk),.music_active(1'b0),.music_write(1'b0),.music_addr(12'd0),
        .music_data(16'd0),.music_cursor(16'd0),.x(x),.y(y),.screen_write(1'b0),
        .first_write(1'b0),.cursor_write(cursor_we),.theme_write(1'b0),.address(15'd0),
        .write_data(32'h1c000),.aligned(32'd0),.lanes(4'd0),.rgb(desktop),.read_pair(),
        .clip_count(9'd0),.clip_sprite(13'd0),.wall_valid(wall),.wall_rgb(rgb));
`endif
    task send;
        input integer slot,total,seq;
        integer i;
        begin
            {packet[46],packet[47],packet[48],packet[49]}=32'h01280002;
            {packet[50],packet[51],packet[52],packet[53]}=32'h01020304;
            {packet[54],packet[55],packet[56],packet[57]}=seq;
            {packet[58],packet[59]}=slot;
            {packet[60],packet[61]}=total;
            {packet[62],packet[63],packet[64],packet[65]}=32'h05000000;
            for (i=0;i<640;i=i+1) {packet[67+2*i],packet[66+2*i]}=pattern(slot,i);
`ifdef WALL_PREVIEW
            if (total==480 && slot<480) for (i=0;i<640;i=i+1)
                {packet[67+2*i],packet[66+2*i]}=photo[slot*640+i];
`endif
            repeat(64) @(negedge clk);
            offer=1;
            while (!pop) @(negedge clk);
            @(negedge clk); offer=0;
        end
    endtask
    task blank;
        begin
            repeat(150) @(negedge clk); vsync=0; repeat(5) @(negedge clk);
            vsync=1; repeat(150) @(negedge clk);
        end
    endtask
    task scan;
        input integer native;
        integer row,col;
        reg [11:0] expect_rgb;
        begin
            for (row=0;row<480;row=row+1) begin
                for (col=0;col<=640;col=col+1) begin
                    valid=col<640; x=col; y=row; @(negedge clk);
                    if (col) begin
                        expect_rgb=native ? pattern(row,col-1) :
                              pattern(row/4,(row%4)/2*320+(col-1)/2);
`ifdef WALL_PREVIEW
                        if (native) begin
                            expect_rgb=photo[row*640+col-1];
                            if ((^desktop)===1'bx) $fatal(1,"undefined UI pixel");
                            if (out) $fdisplay(out,"%03x",desktop);
                        end
`endif
                        if (rgb!==expect_rgb || fault) $fatal(1,"scan %d,%d got %h need %h",col-1,row,rgb,expect_rgb);
                    end
                end
                repeat(159) @(negedge clk);
            end
        end
    endtask
    integer j;
    initial begin
        repeat(6) @(negedge clk); reset=0;
        repeat(5) @(negedge clk);
        if (ready!==0) $fatal(1,"no calibration");
        calib=1; repeat(6) @(negedge clk);
        if (!ready) $fatal(1,"ready");
`ifdef WALL_PREVIEW
        $readmemh("photo.hex",photo);
        $readmemh("home_cells.hex",screen.cells);
        $readmemh("home_history.hex",screen.history);
        out=$fopen("campus_rgb.hex","w");
        cursor_we=1; @(negedge clk); cursor_we=0;
`endif
        mmio('h28,'h01020304); mmio('h24,57); mmio('h2c,7);
        send(5,480,8); send(480,480,7); send(0,120,7);
        for (j=479;j>=0;j=j-1) if (j!=5) send(j,480,7);
        send(0,480,7); blank;
        if (wall || active || rx.rejected!=4) $fatal(1,"invalid, incomplete or duplicate");
        address='h80; @(negedge clk);
        if (status!==32'hffffffdf) $fatal(1,"missing bitmap %h",status);
        send(5,480,7); blank;
        if (!wall || !wall_page || active || fault) $fatal(1,"wall page");
        mmio('h24,0); scan(1);
`ifdef WALL_PREVIEW
        $fclose(out); out=0;
`endif
        mmio('h24,9); mmio('h2c,8);
        for (j=0;j<120;j=j+1) send(j,120,8);
        mmio('h24,13); blank;
        if (active || front) $fatal(1,"paused flip");
        mmio('h24,9); blank;
        if (!active || !front || full) $fatal(1,"320 flip");
        scan(0);
        mmio('h24,0); blank;
        if (!wall || active) $fatal(1,"wall restore");
        scan(1);
        mmio('h24,64); blank;
        if (wall) $fatal(1,"wall off");
        $display("PASS DDR frame_rx + AXI stalls + 480/120 parts + repair + pause + wall restore");
        $finish;
    end
    initial begin #150000000; $fatal(1,"timeout"); end
endmodule
