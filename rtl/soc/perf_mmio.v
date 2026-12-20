`timescale 1ns/1ps
// Two coherent snapshots allow software to bracket a kernel with two
// stores. Reading the eight counters later costs no measured cycles.
module perf_mmio(
    input wire clk, reset, enable, capture,
    input wire [6:0] events,
    input wire [3:0] address,
    output wire [31:0] read_data
);
    wire [7:0] tick = {events,1'b1};
    reg [31:0] count[0:7];
    reg [31:0] first[0:7], last[0:7];
    integer i;
    always @(posedge clk) begin
        for (i=0;i<8;i=i+1) begin
            if (reset) begin
                count[i]<=0;
                first[i]<=0;
                last[i]<=0;
            end else begin
                if (enable && tick[i]) count[i]<=count[i]+1'b1;
                if (capture && !address[3]) first[i]<=count[i];
                if (capture && address[3]) last[i]<=count[i];
            end
        end
    end
    assign read_data = address[3] ? last[address[2:0]] : first[address[2:0]];
endmodule
