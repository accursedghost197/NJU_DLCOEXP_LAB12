`timescale 1ns / 1ps

module ps2_keyboard(
    input wire clk,
    input wire clrn,
    input wire ps2_clk,
    input wire ps2_data,
    output wire [7:0] data,
    output wire ready,
    input wire nextdata_n,
    output reg overflow
);

    reg [9:0] buffer;
    reg [7:0] fifo[7:0];
    reg [2:0] w_ptr, r_ptr;
    reg [3:0] count;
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
            w_ptr <= 3'd0;
            r_ptr <= 3'd0;
            fifo_count <= 4'd0;
            overflow <= 1'b0;
        end else begin
            if (sampling) begin
                if (count == 4'd10)
                    count <= 4'd0;
                else begin
                    buffer[count] <= ps2_data_sync[2];
                    count <= count + 4'd1;
                end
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
