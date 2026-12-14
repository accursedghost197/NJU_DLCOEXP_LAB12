`timescale 1ns/1ps
// Clause 22 read-only poller for LAN8720A, strapped at PHY address 1.
// Hold nRST low for 2 ms. Read BMSR and SCSR on alternate transactions.
module phy_status #(parameter RESET_TICKS=100000)(
    input wire clk, reset, input wire mdi,
    output reg rst_n, output wire mdc, mdo, drive,
    output reg link, full100
);
    reg [17:0] delay;
    reg [5:0] phase, bit_no;
    reg special;
    reg [15:0] data;
    reg no_ack;
    wire [13:0] header = {4'b0110,5'd1,special ? 5'd31:5'd1};
    assign mdc = phase[5];
    assign drive = rst_n && bit_no < 46;
    assign mdo = bit_no < 32 ? 1'b1 : header[45-bit_no];
    always @(posedge clk) begin
        if (reset) begin
            delay<=0; rst_n<=0; phase<=0; bit_no<=0; special<=0;
            link<=0; full100<=0; data<=0; no_ack<=1;
        end else if (!rst_n) begin
            if (delay==RESET_TICKS-1) rst_n<=1;
            else delay<=delay+1'b1;
        end else begin
            phase<=phase+1'b1;
            if (phase==31) begin
                if (bit_no==47) no_ack<=mdi;
                if (bit_no>=48) data<={data[14:0],mdi};
            end
            if (phase==63) begin
                bit_no<=bit_no+1'b1;
                if (bit_no==63) begin
                    special<=!special;
                    if (!special) begin
                        link<=!no_ack && data[2];
                        if (no_ack || !data[2]) full100<=0;
                    end else full100<=link && !no_ack && data[12] && data[4:2]==3'b110;
                end
            end
        end
    end
endmodule
