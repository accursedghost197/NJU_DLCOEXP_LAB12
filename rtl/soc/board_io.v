`timescale 1ns/1ps
// Exact, aligned word permissions are shared by ROM and the app firewall.
// SW0 resets these registers. CPU restarts preserve the last visible result.
module board_io #(parameter integer MS=25000)(
    input wire clk,reset,load,store,
    input wire player, input wire [15:0] elapsed,
    input wire [2:0] memop,
    input wire [31:0] address,wdata,millis,
    input wire [15:0] switches,
    input wire [4:0] buttons,
    output wire allowed,
    output reg [31:0] rdata,
    output reg [15:0] leds,
    output reg [7:0] an,
    output reg [6:0] seg,
    output reg dp
);
    localparam BASE=32'h00700000;
    wire word=memop==3'b010;
    wire writable=address==BASE+8 || address==BASE+12 ||
                  address==BASE+16 || address==BASE+20;
    wire readable=writable || address==BASE || address==BASE+4 || address==BASE+24;
    assign allowed=word && ((load && readable) || (store && writable));
    wire write=store && word && writable;

    (* ASYNC_REG="TRUE" *) reg [15:0] sw_meta,sw;
    (* ASYNC_REG="TRUE" *) reg [4:0] btn_meta,btn;
    always @(posedge clk) begin
        sw_meta<=switches; sw<=sw_meta;
        btn_meta<=buttons; btn<=btn_meta;
    end
    reg [4:0] stable,previous,pressed;
    reg [2:0] debounce [0:4];
    reg [31:0] digits;
    reg [15:0] mask;
    reg [(MS>1?$clog2(MS):1)-1:0] divider;
    reg [2:0] digit;
    wire tick=divider==MS-1;
    integer i;
    always @(posedge clk) begin
        if (reset) begin
            divider<=0; digit<=0;
            stable<=0; previous<=0; pressed<=0;
            for (i=0;i<5;i=i+1) debounce[i]<=0;
            leds<=1; digits<=0; mask<=0;
        end else begin
            previous<=stable;
            pressed<=(pressed & ~(write && address==BASE+20 ? wdata[4:0]:5'd0)) |
                     (stable & ~previous);
            if (write) case(address)
                BASE+8: leds<=wdata[15:0];
                BASE+12: digits<=wdata;
                BASE+16: mask<=wdata[15:0];
            endcase
            if (tick) begin
                divider<=0;
                digit<=digit+1'b1;
                // Five consecutive samples per button, independently.
                for (i=0;i<5;i=i+1) begin
                    if (btn[i]==stable[i]) debounce[i]<=0;
                    else if (debounce[i]==4) begin
                        stable[i]<=btn[i]; debounce[i]<=0;
                    end else debounce[i]<=debounce[i]+1'b1;
                end
            end else divider<=divider+1'b1;
        end
    end

    always @* begin
        case(address)
            BASE: rdata={16'b0,sw};
            BASE+4: rdata={27'b0,stable};
            BASE+8: rdata={16'b0,leds};
            BASE+12: rdata=digits;
            BASE+16: rdata={16'b0,mask};
            BASE+20: rdata={27'b0,pressed};
            BASE+24: rdata=millis;
            default: rdata=0;
        endcase
    end

    // Active-low cathodes in gfedcba order. Blank before changing segments.
    // Override the scan only. The application's output registers are preserved.
    wire [31:0] display_digits=player ? {16'b0,elapsed} : digits;
    wire [15:0] display_mask=player ? 16'h040f : mask;
    wire [3:0] value=display_digits[{digit,2'b00}+:4];
    always @(posedge clk) begin
        if (reset || tick || divider==0) an<=8'hff;
        else an<=~((8'b1<<digit) & display_mask[7:0]);
        if (reset) begin seg<=7'h7f; dp<=1; end
        else if (divider==0) begin
            dp<=~display_mask[{1'b1,digit}];
            case(value)
                0: seg<=7'h40;
                1: seg<=7'h79;
                2: seg<=7'h24;
                3: seg<=7'h30;
                4: seg<=7'h19;
                5: seg<=7'h12;
                6: seg<=7'h02;
                7: seg<=7'h78;
                8: seg<=7'h00;
                9: seg<=7'h10;
                10: seg<=7'h08;
                11: seg<=7'h03;
                12: seg<=7'h46;
                13: seg<=7'h21;
                14: seg<=7'h06;
                15: seg<=7'h0e;
            endcase
        end
    end
endmodule
