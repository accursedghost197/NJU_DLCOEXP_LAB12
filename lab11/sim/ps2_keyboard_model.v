`timescale 1ns / 1ps

module ps2_keyboard_model #(
    parameter integer kbd_clk_period = 60
)(
    output reg ps2_clk = 1'b1,
    output reg ps2_data = 1'b1
);
    task kbd_sendframe;
        input [7:0] code;
        input start_bit;
        input bad_parity;
        input bad_stop;
        reg [10:0] send_buffer;
        integer i;
        begin
            send_buffer = {~bad_stop, ((~^code) ^ bad_parity), code, start_bit};
            for (i = 0; i < 11; i = i + 1) begin
                ps2_data = send_buffer[i];
                #(kbd_clk_period / 2) ps2_clk = 1'b0;
                #(kbd_clk_period / 2) ps2_clk = 1'b1;
            end
            ps2_data = 1'b1;
        end
    endtask

    task kbd_sendcode;
        input [7:0] code;
        begin
            kbd_sendframe(code, 1'b0, 1'b0, 1'b0);
        end
    endtask
endmodule
