`timescale 1ns/1ps
// One shot, 93 frames. Change the frame map only at the end of active video.
// Six scans at 25 MHz / (800*525) reproduce the original 100 ms cadence.
(* use_dsp="no" *)
module desktop_reaction(
    input wire clk,reset,valid,home,toggle,
    input wire [9:0] x,y,
    output reg playing,
    output wire opaque,
    output reg [11:0] rgb
);
    reg pending;
    reg [2:0] scans;
    reg [6:0] frame;
    reg [14:0] base;
    wire boundary=valid && x==639 && y==479;
    always @(posedge clk) begin
        if (reset || !home) begin
            pending<=0; playing<=0; frame<=0; scans<=0; base<=0;
        end else if (boundary) begin
            pending<=0;
            if (pending ^ toggle) begin
                playing<=!playing; frame<=0; scans<=0; base<=0;
            end else if (playing) begin
                if (scans==5) begin
                    scans<=0;
                    if (frame==92) begin
                        playing<=0; frame<=0; base<=0;
                    end else begin
                        frame<=frame+1'b1;
                        base<=base+15'd320;
                    end
                end else scans<=scans+1'b1;
            end
        end else if (toggle) pending<=!pending;
    end

    // Each 4x4 tile covers 12x12 pixels at 3x. Omit the empty corners
    // of the first ten rows. Rows 10..17 are stored at full width.
    wire in_box=valid && home && playing && x>=384 && x<624 && y>=232 && y<448;
    wire [7:0] dx=in_box ? x-10'd384 : 0;
    wire [7:0] dy=in_box ? y-10'd232 : 0;
    wire [6:0] u=dx/3, v=dy/3;
    wire [4:0] col=u[6:2], row=v[6:2];
    wire upper=row<10;
    wire visible=in_box && (!upper || (col>=2 && col<18));
    wire [8:0] offset=upper ? {row,4'b0}+col-9'd2 :
                              {row,4'b0}+{row,2'b0}+col-9'd40;
    wire [14:0] addr=base+offset;

    // The synchronous map lookup and tile lookup match VGA's two clocks.
    (* rom_style="block" *) reg [8:0] tile_map [0:29759];
    // Keep the ROM shallow: one word per tile, low nibble of the
    // pixel address selects an RGB444 field in the second stage.
    (* rom_style="distributed" *) reg [191:0] tiles [0:1023];
    initial $readmemh("reaction_map.mem",tile_map);
    initial $readmemh("reaction_tiles.mem",tiles);
    reg [8:0] tile;
    reg [3:0] dot;
    reg face,in_d,in_q;
    wire [191:0] block_pixels=tiles[{face,tile}];
    always @(posedge clk) begin
        in_d<=visible;
        in_q<=in_d;
        if (visible) begin
            tile<=tile_map[addr];
            dot<={v[1:0],u[1:0]};
            face<=upper && col<12;
        end
        if (in_d) rgb<=block_pixels[dot*12 +: 12];
    end
    assign opaque=in_q && |rgb;
endmodule
