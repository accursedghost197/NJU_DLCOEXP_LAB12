`timescale 1ns/1ps
// 160x120 RGB332, nearest-neighbour x4. Both paths have the same
// two-register latency as vga_mmio and the sync/blanking pipeline.
module media_scanout(
    input wire clk, input wire [9:0] x,y,
    input wire pixel_write, input wire [14:0] pixel_addr,
    input wire [7:0] pixel, input wire front, input wire [1:0] mode,
    input wire [11:0] text_rgb, output wire [11:0] rgb
);
    wire [14:0] addr={y[8:2],7'b0}+{y[8:2],5'b0}+x[9:2];
    // A monolithic 19200x8 memory infers eight 32Kx1 blocks per page.
    // Split at 4096-byte boundaries so each page fits five 4Kx9 blocks.
    wire [7:0] fetched[0:4];
    reg [2:0] bank;
    wire [7:0] color=fetched[bank];
    genvar i;
    generate for (i=0; i<5; i=i+1) begin : banks
        (* ram_style="block" *) reg [7:0] page0[0:4095], page1[0:4095];
        reg [7:0] a,b;
        wire store=pixel_write && pixel_addr[14:12]==i;
        always @(posedge clk) begin
            if (store && front) page0[pixel_addr[11:0]]<=pixel;
            if (store && !front) page1[pixel_addr[11:0]]<=pixel;
            a<=page0[addr[11:0]];
            b<=page1[addr[11:0]];
        end
        assign fetched[i]=front ? b:a;
    end endgenerate
    reg [11:0] picture, pattern_d, pattern_q;
    function [11:0] bars;
        input [9:0] col,row;
        begin
            if (col<12 && row<12) bars=12'hf00;
            else if (col>=628 && row<12) bars=12'h0f0;
            else if (col<12 && row>=468) bars=12'h00f;
            else if (col>=628 && row>=468) bars=12'hff0;
            else if (col==0 || col==639 || row==0 || row==479) bars=12'hfff;
            else if (col<80) bars=12'hfff;
            else if (col<160) bars=12'hff0;
            else if (col<240) bars=12'h0ff;
            else if (col<320) bars=12'h0f0;
            else if (col<400) bars=12'hf0f;
            else if (col<480) bars=12'hf00;
            else if (col<560) bars=12'h00f;
            else bars=12'h000;
        end
    endfunction
    always @(posedge clk) begin
        bank<=addr[14:12];
        picture<={color[7:5],color[7],color[4:2],color[4],color[1:0],color[1:0]};
        pattern_d<=bars(x,y);
        pattern_q<=pattern_d;
    end
    assign rgb=mode==1 ? picture : mode==2 ? pattern_q : text_rgb;
endmodule
