`timescale 1ns/1ps
// Two pixel clocks, matching the text and sprite paths. The only artwork
// stored here is one column profile. Animation advances during blanking.
module dusk(
    input wire clk, reset, active, paused, valid,
    input wire [9:0] x,y,
    output reg [11:0] rgb
);
    reg [11:0] frame;
    always @(posedge clk)
        if (reset) frame<=0;
        else if (active && !paused && valid && x==639 && y==479) frame<=frame+1'b1;

    wire [8:0] u=active && valid ? x[9:1] : 9'd0;
    wire [7:0] v=active && valid ? y[8:1] : 8'd0;
    (* rom_style="distributed" *) reg [27:0] profile[0:319];
    initial $readmemh("dusk.mem",profile);
    wire [23:0] ridge=profile[u][23:0];
    wire upper=v<70;
    wire [7:0] cloud_x=u[7:0]-(upper ? frame[11:4]+8'd18 : frame[10:3]+8'd64);
    wire [7:0] depth=(upper ? 8'd47 : 8'd92)-v;
    wire [3:0] height=profile[cloud_x][27:24];

    // Soft stepped sky with a narrow ordered dither between bands.
    function [11:0] sky;
        input [4:0] band;
        case (band)
            0,1: sky=12'h225;  2: sky=12'h336;  3: sky=12'h436;
            4: sky=12'h547;  5: sky=12'h648;  6: sky=12'h758;
            7: sky=12'h958;  8: sky=12'hb68;  9: sky=12'hd78;
            10: sky=12'he87; 11: sky=12'hf97; 12: sky=12'hfa7;
            default: sky=12'hfc8;
        endcase
    endfunction
    // Horizontal half-widths of a 53-dot sun.
    function [4:0] radius;
        input [4:0] dy;
        case (dy)
            0: radius=26;
            1,2,3,4,5,6,7: radius=25;
            8,9,10: radius=24;
            11,12: radius=23;
            13: radius=22;
            14,15: radius=21;
            16: radius=20;
            17: radius=19;
            18: radius=18;
            19: radius=17;
            20: radius=16;
            21: radius=15;
            22: radius=13;
            23: radius=12;
            24: radius=10;
            25: radius=7;
            default: radius=0;
        endcase
    endfunction
    wire [8:0] dx=u<236 ? 9'd236-u : u-9'd236;
    wire [7:0] dy=v<78 ? 8'd78-v : v-8'd78;
    wire [7:0] tone=v+{7'd0,u[0]^v[0]};
    // Offset each patch of the star field and stagger its glint.
    wire [4:0] sx=u[4:0]^{v[5:4],u[7:5]};
    wire [3:0] sy=v[3:0]^{u[6:5],v[4],u[8]};
    wire [2:0] flash=frame[6:4]+u[7:5]+v[6:4];
    wire star=sx==14 && sy==7;
    wire rays=(sx==14 && (sy==6 || sy==8)) || (sy==7 && (sx==13 || sx==15));
    wire [11:0] sky_rgb=sky(tone[7:3]);
    wire [11:0] sun_rgb=v<74 ? 12'hffd : v<86 ? 12'hfe9 : 12'hfc7;

    // Each row of water carries a different phase and velocity. Modulo
    // arithmetic makes the ripples wrap seamlessly at the counter rollover.
    // Scramble adjacent scanlines so highlights break up into small pools.
    wire [7:0] phase={v[4:1],v[5:2]}^{v[2],v[5],v[1],v[3],v[5],v[3:1]};
    wire [7:0] wave=u[7:0]+phase+(v[1] ? frame[10:3] : ~frame[11:4]);
    wire [8:0] reach=u<195 ? 9'd195-u : u-9'd195;
    wire [11:0] lake=v<164 ? 12'h958 : v<172 ? 12'h748 :
                     v<184 ? 12'h547 : v<204 ? 12'h436 : 12'h325;
    reg [11:0] sky_d,water_d;
    reg lake_d,near_d,mid_d,far_d,cloud_d,rim_d,sun_d,upper_d;
    always @(posedge clk) begin
        upper_d<=upper;
        cloud_d<=depth<height;
        rim_d<=depth==0;
        sun_d<=dy<=26 && dx<=radius(dy[4:0]) && v!=89 && v!=96 && v!=97 && v!=101;
        sky_d<=v<56 && star ? (flash<3 ? 12'hffe : 12'hbab) :
               v<56 && rays && flash==0 ? 12'hfdb : sky_rgb;
        far_d<=v>=ridge[23:16];
        mid_d<=v>=ridge[15:8];
        near_d<=v>=ridge[7:0];
        lake_d<=v>=160;
        water_d<=v[0] && reach<60 && wave[4:0]<(v[3] ? 9 : 5) ?
                 (reach<32 ? 12'hfc8 : 12'he88) :
                 v[0] && wave[5:0]<6 ? 12'h869 : lake;
    end
    reg [11:0] sun_color_d;
    always @(posedge clk) begin
        sun_color_d<=sun_rgb;
        rgb<=lake_d ? water_d :
             near_d ? 12'h224 : mid_d ? 12'h435 : far_d ? 12'h856 :
             cloud_d ? (rim_d ? 12'hfba : upper_d ? 12'ha79 : 12'he89) :
             sun_d ? sun_color_d : sky_d;
    end
endmodule
