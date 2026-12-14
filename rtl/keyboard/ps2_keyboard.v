`timescale 1ns / 1ps

module ps2_keyboard(
    input wire clk,
    input wire clrn,
    input wire ps2_clk,
    input wire ps2_data,
    output wire [7:0] data,
    output wire ready,
    input wire nextdata_n,
    output reg overflow,
    output reg frame_error
);

    reg [9:0] buffer;
    reg [7:0] fifo[7:0];
    reg [2:0] w_ptr, r_ptr;
    reg [3:0] count;
    // The terminal clock is 25 MHz. A 1 ms gap aborts an incomplete frame.
    reg [14:0] idle_ticks;
    reg [3:0] fifo_count;
    (* ASYNC_REG = "TRUE" *) reg [2:0] ps2_clk_sync;
    (* ASYNC_REG = "TRUE" *) reg [2:0] ps2_data_sync;

    wire sampling = ps2_clk_sync[2] & ~ps2_clk_sync[1];
    wire pop = ready && !nextdata_n;
    wire frame_valid = sampling && (count == 4'd10) &&
                       !buffer[0] && ps2_data_sync[2] &&
                       (^buffer[9:1]);
    wire push = frame_valid && ((fifo_count < 4'd8) || pop);

    assign ready = (fifo_count != 4'd0);
    assign data = fifo[r_ptr];

    always @(posedge clk) begin
        if (!clrn) begin
            ps2_clk_sync <= 3'b111;
            ps2_data_sync <= 3'b111;
        end else begin
            ps2_clk_sync <= {ps2_clk_sync[1:0], ps2_clk};
            ps2_data_sync <= {ps2_data_sync[1:0], ps2_data};
        end
    end

    always @(posedge clk) begin
        if (!clrn) begin
            buffer <= 10'd0;
            count <= 4'd0;
            idle_ticks <= 0;
            frame_error <= 0;
            w_ptr <= 3'd0;
            r_ptr <= 3'd0;
            fifo_count <= 4'd0;
            overflow <= 1'b0;
        end else begin
            frame_error <= 0;
            if (sampling) begin
                idle_ticks <= 0;
                if (count == 4'd10) begin
                    count <= 4'd0;
                    frame_error <= !frame_valid;
                end else if (count != 0 || !ps2_data_sync[2]) begin
                    buffer[count] <= ps2_data_sync[2];
                    count <= count + 4'd1;
                end
            end else if (count != 0) begin
                if (idle_ticks == 15'd24999) begin
                    count <= 0;
                    idle_ticks <= 0;
                    frame_error <= 1;
                end else idle_ticks <= idle_ticks + 1'b1;
            end

            if (push) begin
                fifo[w_ptr] <= buffer[8:1];
                w_ptr <= w_ptr + 3'd1;
            end

            if (pop)
                r_ptr <= r_ptr + 3'd1;

            case ({push, pop})
                2'b10: fifo_count <= fifo_count + 4'd1;
                2'b01: fifo_count <= fifo_count - 4'd1;
                default: fifo_count <= fifo_count;
            endcase

            if (frame_valid && !push)
                overflow <= 1'b1;
        end
    end

endmodule
