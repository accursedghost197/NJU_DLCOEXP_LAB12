`timescale 1ns/1ps
// VGA-only startup animation. Neither the CPU nor the keyboard FIFO is stalled.
// Advance in vertical blank and borrow the text font for the first 112 frames.
module boot_splash(
    input wire clk,reset,skip,link,valid,
    input wire [9:0] x,y,
    input wire [8:0] glyph,
    output wire active, output reg [11:0] font_addr,
    output wire [11:0] rgb
);
    reg [6:0] frame;
    assign active=frame<112;
    always @(posedge clk)
        if (reset) frame<=0;
        else if (skip) frame<=112;
        else if (active && valid && x==639 && y==479) frame<=frame+1'b1;

    // The title is magnified 4x. The two smaller labels reuse the same font.
    localparam [47:0] TITLE="MilkOS";
    localparam [255:0] SUB="     N J U   /   L A B  1 2     ";
    localparam [255:0] UP="      ETHERNET   /   LINK       ";
    localparam [255:0] DOWN="      ETHERNET   /   IDLE       ";
    localparam [255:0] HINT="        ANY KEY TO SKIP         ";
    wire [9:0] tx=x-224;
    wire [9:0] cx=x-192;
    wire title=y>=160 && y<224 && tx<192;
    wire small_text=cx<256 && (y[9:4]==15 || y[9:4]==21 || y[9:4]==27);
    wire [255:0] label_text=y[9:4]==15 ? SUB : y[9:4]==27 ? HINT : link ? UP : DOWN;
    wire [7:0] code=title ? TITLE[(5-tx[7:5])*8+:8] : label_text[(31-cx[7:3])*8+:8];
    reg [2:0] bit_d,bit_q;
    reg text_d,text_q;
    reg [11:0] ink_d,ink_q,bg_d,bg_q;
    wire [9:0] dx=x>=320 ? x-320 : 319-x;
    wire [9:0] dy=y>=112 ? y-112 : 111-y;
    wire [4:0] phase=frame[4:0]+{dx[5:4],3'b000};
    wire [3:0] pulse=phase[4] ? ~phase[3:0] : phase[3:0];
    wire mark=dx<40 && (dx[3:0]<6 || dx[3:0]>=10) &&
              dy < (dx<8 ? 24 : dx<24 ? 15 : 6)+pulse;
    wire [9:0] progress=x-208;
    wire [7:0] stars={x[8:5],y[8:5]};
    wire star=x[4:0]==(stars[7:3]^stars[4:0]) && y[4:0]==(stars[4:0]^5'h17)
              && stars[2:1]==2 && (dx>160 || y<52 || y>390);
    wire [11:0] sky=y<64 || y>=416 ? 12'h112 : y<112 || y>=368 ? 12'h113 : 12'h123;
    always @(posedge clk) begin
        font_addr<={code,title ? y[5:2]-4'd8 : y[3:0]};
        bit_d<=title ? tx[4:2] : cx[2:0];
        bit_q<=bit_d;
        text_d<=title || small_text;
        text_q<=text_d;
        ink_d<=title ? (x<352 ? 12'heff : 12'h5ed) :
               y[9:4]==21 ? (link ? 12'h5ed : 12'hfd8) : 12'h9bc;
        ink_q<=ink_d;
        bg_d<=mark ? (dx<24 ? 12'h5ed : 12'hfd8) :
              progress<224 && y>=300 && y<305 ?
                (progress<{frame,1'b0} ? 12'h5ed : 12'h345) :
              star ? ((stars[6:4]==frame[5:3]) ? 12'hfff : 12'h568) : sky;
        bg_q<=bg_d;
    end
    assign rgb=text_q && glyph[bit_q] ? ink_q : bg_q;
endmodule
