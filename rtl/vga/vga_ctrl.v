`timescale 1ns / 1ps

module vga_ctrl #(
    parameter h_frontporch = 96,
    parameter h_active = 144,
    parameter h_backporch = 784,
    parameter h_total = 800,
    parameter v_frontporch = 2,
    parameter v_active = 35,
    parameter v_backporch = 515,
    parameter v_total = 525
)(
    input wire pclk,
    input wire reset,
    input wire [11:0] vga_data,
    output wire [9:0] h_addr,
    output wire [9:0] v_addr,
    output reg hsync,
    output reg vsync,
    output wire valid,
    output wire [3:0] vga_r,
    output wire [3:0] vga_g,
    output wire [3:0] vga_b
);

    reg [9:0] x_cnt;
    reg [9:0] y_cnt;
    reg valid_d, valid_q, hs_d, vs_d;
    wire h_valid;
    wire v_valid;

    always @(posedge pclk) begin
        if (reset)
            x_cnt <= 10'd1;
        else if (x_cnt == h_total)
            x_cnt <= 10'd1;
        else
            x_cnt <= x_cnt + 10'd1;
    end

    always @(posedge pclk) begin
        if (reset)
            y_cnt <= 10'd1;
        else if (y_cnt == v_total && x_cnt == h_total)
            y_cnt <= 10'd1;
        else if (x_cnt == h_total)
            y_cnt <= y_cnt + 10'd1;
    end

    assign h_valid = (x_cnt > h_active) && (x_cnt <= h_backporch);
    assign v_valid = (y_cnt > v_active) && (y_cnt <= v_backporch);
    assign valid = h_valid && v_valid;
    assign h_addr = h_valid ? (x_cnt - 10'd145) : 10'd0;
    assign v_addr = v_valid ? (y_cnt - 10'd36) : 10'd0;

    always @(posedge pclk) begin
        if (reset) begin
            hsync <= 1'b1;
            vsync <= 1'b1;
            valid_d <= 0; valid_q <= 0; hs_d <= 1; vs_d <= 1;
        end else begin
            hsync <= hs_d;
            hs_d <= (x_cnt > h_frontporch);
            vsync <= vs_d;
            vs_d <= (y_cnt > v_frontporch);
            valid_d <= valid;
            valid_q <= valid_d;
        end
    end

    assign vga_r = (valid_q && !reset) ? vga_data[11:8] : 4'h0;
    assign vga_g = (valid_q && !reset) ? vga_data[7:4] : 4'h0;
    assign vga_b = (valid_q && !reset) ? vga_data[3:0] : 4'h0;

endmodule

