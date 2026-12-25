`timescale 1ns/1ps
// Validate the dedicated UDP 4013 lane while the MAC stages the packet.
// No CPU copy. The RAM offer is only published after FCS and both sums.
module media_guard(
    input wire clk, store,
    input wire [10:0] index,
    input wire [7:0] data,
    input wire [10:0] size,
    output wire valid
);
    reg [7:0] previous;
    reg [15:0] ip_len, udp_len, fragment, fragments, payload_len;
    reg invalid;
    reg [15:0] ip_sum, udp_sum;
    wire [15:0] word_in={previous,data};
    function [15:0] plus;
        input [15:0] a,b;
        reg [16:0] sum;
        begin
            sum={1'b0,a}+b;
            plus=sum[15:0]+sum[16];
        end
    endfunction
    always @(posedge clk) if (store) begin
        previous<=data;
        if (index==0) begin
            invalid<=0; ip_sum<=0; udp_sum<=16'd17;
        end
        if (index[0]) begin
            if (index>=15 && index<=33) ip_sum<=plus(ip_sum,word_in);
            // Pseudoheader includes the IP addresses, protocol and UDP length.
            if (index>=27 && index<=33) udp_sum<=plus(udp_sum,word_in);
            else if (index==39) udp_sum<=plus(plus(udp_sum,word_in),word_in);
            else if (index>=35 && index<42) udp_sum<=plus(udp_sum,word_in);
            else if (index>=43 && index<34+udp_len) udp_sum<=plus(udp_sum,word_in);
            case (index)
                1: if (word_in!=16'h0212) invalid<=1;
                3: if (word_in!=0) invalid<=1;
                5: if (word_in!=2) invalid<=1;
                15: if (previous!=8'h45) invalid<=1;
                17: ip_len<=word_in;
                21: if (|(word_in & 16'hbfff)) invalid<=1;
                23: if (!previous || data!=17) invalid<=1;
                27,31: if (word_in!=16'hc0a8) invalid<=1;
                29: if (word_in!=16'h4d01) invalid<=1;
                33: if (word_in!=16'h4d02) invalid<=1;
                35: if (word_in!=4013) invalid<=1;
                39: udp_len<=word_in;
                41: if (!word_in) invalid<=1;
                43: if (word_in!=16'h4c31) invalid<=1;
                45: if (word_in!=16'h324e) invalid<=1;
                47: if (previous!=1) invalid<=1;
                59: fragment<=word_in;
                61: fragments<=word_in;
                63: payload_len<=word_in;
                65: if (word_in!=0) invalid<=1;
            endcase
        end else if (index>=42 && index+1==34+udp_len)
            udp_sum<=plus(udp_sum,{data,8'b0});
    end
    assign valid=!invalid && size>=66 && size<=1346 && ip_len==size-14 &&
                 udp_len==size-34 && payload_len==size-66 && fragment<fragments &&
                 ip_sum==16'hffff && udp_sum==16'hffff;
endmodule
