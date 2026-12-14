`timescale 1ns/1ps
// 100 Mb/s, full duplex. Interface to synchronous byte RAMs. Packet lengths
// include the Ethernet header and padding, exclude preamble, SFD and FCS.
module rmii_mac(
    input wire clk, reset, enable,
    input wire crs, rxerr, input wire [1:0] rxd,
    output reg txen, output reg [1:0] txd,
    output wire rx_write, output wire [7:0] rx_byte,
    output reg [10:0] rx_index, output wire rx_good, rx_bad,
    input wire tx_request, input wire [10:0] tx_length,
    output reg [10:0] tx_index, input wire [7:0] tx_byte,
    output reg tx_done
);
    function [31:0] crc2;
        input [31:0] c;
        input [1:0] bits;
        reg [31:0] t;
        begin
            t=(c>>1)^({32{c[0]^bits[0]}} & 32'hedb88320);
            crc2=(t>>1)^({32{t[0]^bits[1]}} & 32'hedb88320);
        end
    endfunction

    reg [5:0] preamble;
    reg active, corrupt;
    reg [1:0] phase;
    reg [7:0] shift;
    reg [31:0] rx_crc;
    // CRS_DV can toggle at the end of the packet. The second dibit of
    // each aligned nibble qualifies both dibits. Delay CRC by one dibit
    // so a trailing idle pair cannot enter the residual.
    wire ending=active && phase[0] && !crs;
    assign rx_byte={rxd,shift[7:2]};
    assign rx_write=active && phase==3 && crs && rx_index<1518;
    assign rx_good=ending && !corrupt && phase==1 && rx_index>=64 &&
                   rx_index<=1518 && rx_crc==32'hdebb20e3;
    assign rx_bad=ending && !rx_good;
    always @(posedge clk) begin
        if (reset || !enable || ending) begin
            active<=0; preamble<=0; corrupt<=0; rx_index<=0;
            phase<=0; rx_crc<=32'hffffffff;
        end else if (!active) begin
            if (crs && rxd==1 && !rxerr) begin
                if (preamble!=63) preamble<=preamble+1'b1;
            end else begin
                // The PHY may consume part of the preamble during lock.
                if (crs && rxd==3 && preamble>=7 && !rxerr) active<=1;
                preamble<=0;
            end
        end else begin
            shift<=rx_byte;
            phase<=phase+1'b1;
            if (rxerr || rx_index>1518) corrupt<=1;
            if (phase[0]) rx_crc<=crc2(crc2(rx_crc,shift[7:6]),rxd);
            if (phase==3 && rx_index<1519) rx_index<=rx_index+1'b1;
        end
    end

    localparam IDLE=0, PRE=1, DATA=2, FCS=3, GAP=4;
    reg [2:0] state;
    reg [5:0] count;
    reg [31:0] tx_crc;
    reg [7:0] shifter;
    wire [1:0] pair=count[1:0]!=0 ? shifter[1:0] :
                    tx_index<tx_length ? tx_byte[1:0] : 2'b0;
    always @(posedge clk) begin
        txen<=0; txd<=0; tx_done<=0;
        if (reset) begin
            state<=IDLE; tx_index<=0; count<=0; tx_crc<=32'hffffffff;
        end else if (!enable) begin
            state<=IDLE;
            tx_done<=tx_request;
        end else case (state)
            IDLE: if (tx_request && !tx_done) begin
                tx_index<=0; state<=PRE; count<=0; tx_crc<=32'hffffffff;
            end
            PRE: begin
                txen<=1; txd<=count==31 ? 3:1;
                count<=count+1'b1;
                if (count==31) begin count<=0; state<=DATA; end
            end
            DATA: begin
                txen<=1; txd<=pair;
                tx_crc<=crc2(tx_crc,pair);
                count<=count+1'b1;
                shifter<=count[1:0]==0 ? (tx_index<tx_length ? tx_byte>>2:0) : shifter>>2;
                if (count[1:0]==2) tx_index<=tx_index+1'b1;
                if (count[1:0]==3 && tx_index>=60 && tx_index>=tx_length) begin
                    state<=FCS; count<=0;
                end
            end
            FCS: begin
                txen<=1; txd<=~tx_crc[1:0]; tx_crc<=tx_crc>>2;
                count<=count+1'b1;
                if (count==15) begin state<=GAP; count<=0; tx_done<=1; end
            end
            GAP: begin
                count<=count+1'b1;
                if (count==47) state<=IDLE;
            end
            default: state<=IDLE;
        endcase
    end
endmodule
