`timescale 1ns/1ps
module timer_mmio #(parameter integer CLOCK_HZ = 25000000,
                    parameter integer MS = CLOCK_HZ >= 1000 ? CLOCK_HZ / 1000 : 1)(
    input wire clk, reset,
    output reg [31:0] seconds, millis
);
    localparam WIDTH = CLOCK_HZ > 1 ? $clog2(CLOCK_HZ) : 1;
    reg [WIDTH-1:0] ticks;
    reg [WIDTH-1:0] subms;
    always @(posedge clk) begin
        if (reset) begin subms <= 0; millis <= 0; end
        else if (subms == MS-1) begin subms <= 0; millis <= millis + 1'b1; end
        else subms <= subms + 1'b1;
    end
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
