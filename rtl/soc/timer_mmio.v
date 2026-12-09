`timescale 1ns/1ps
module timer_mmio #(parameter integer CLOCK_HZ = 25000000)(
    input wire clk, reset,
    output reg [31:0] seconds
);
    localparam WIDTH = CLOCK_HZ > 1 ? $clog2(CLOCK_HZ) : 1;
    reg [WIDTH-1:0] ticks;
    always @(posedge clk) begin
        if (reset) begin
            ticks <= 0;
            seconds <= 0;
        end else if (ticks == CLOCK_HZ - 1) begin
            ticks <= 0;
            seconds <= seconds + 1'b1;
        end else ticks <= ticks + 1'b1;
    end
endmodule
