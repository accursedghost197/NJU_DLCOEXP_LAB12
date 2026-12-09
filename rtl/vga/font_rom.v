`timescale 1ns/1ps
module font_rom(
    input wire clk,
    input wire [11:0] addr,
    output reg [8:0] glyph
);
    (* rom_style = "block" *) reg [8:0] rows [0:4095];
    initial $readmemh("font.mem", rows);
    always @(posedge clk) glyph <= rows[addr];
endmodule
