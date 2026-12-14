`timescale 1ns/1ps
module keyboard_mmio(
    input wire clk, reset, ps2_clk, ps2_data, pop,
    output wire ready,
    output wire [15:0] data,
    output reg [31:0] drops
);
    reg [15:0] chars [0:31];
    reg [5:0] head, tail;
    wire [7:0] scan;
    wire [15:0] key;
    wire scan_ready, frame_error;
    assign ready = head != tail;
    assign data = chars[head[4:0]];
    wire full = (head[4:0] == tail[4:0]) && (head[5] != tail[5]);
    // Always consume breaks, even when the event FIFO is full.
    wire consume = scan_ready;

    ps2_keyboard receiver(.clk(clk), .clrn(!reset), .ps2_clk(ps2_clk), .ps2_data(ps2_data),
                          .data(scan), .ready(scan_ready), .nextdata_n(!consume), .overflow(),
                          .frame_error(frame_error));
    // A damaged break sequence must not leave modifiers or prefixes latched.
    key_decode decoder(.clk(clk), .reset(reset || frame_error), .consume(consume), .scan(scan), .event_data(key));

    always @(posedge clk) begin
        if (reset) begin
            head <= 0;
            tail <= 0;
            drops <= 0;
        end else begin
            if (pop && ready) head <= head + 1'b1;
            if (key[7:0] != 0 && full && !pop) drops <= drops + 1;
            else if (key[7:0] != 0) begin
                chars[tail[4:0]] <= key;
                tail <= tail + 1'b1;
            end
        end
    end
endmodule
