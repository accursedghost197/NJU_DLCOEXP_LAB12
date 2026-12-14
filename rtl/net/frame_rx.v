`timescale 1ns/1ps
// Consumer of the verified media slot. Everything on this side of the
// ownership toggle runs at the pixel clock, including the MMIO strobes.
module frame_rx(
    input wire clk, reset, vsync,
    input wire [15:0] address, input wire write, input wire [31:0] wdata,
    output reg [31:0] read_data,
    input wire ready, input wire [10:0] size, input wire [7:0] data,
    output wire [10:0] rd_addr, output wire pop, streaming,
    output wire pixel_write, output wire [14:0] pixel_addr,
    output reg front, output reg [1:0] mode
);
    reg [2:0] control;
    reg [31:0] session, expected, shown, rejected;
    reg [15:0] mask;
    reg armed, displayed, vs_d, started;
    reg reading, accept;
    reg [10:0] index;
    reg [31:0] history;
    reg [3:0] fragment;
    reg [14:0] base;
    wire set_mode=write && address==16'h24;
    wire arm=write && address==16'h2c && streaming;
    wire stop=set_mode && !wdata[0];
    wire [31:0] field={history[23:0],data};
    wire [15:0] bit_mask=16'b1<<fragment;
    wire complete=&mask;
    wire last=reading && index==1265;
    wire blank=vs_d && !vsync;
    assign streaming=control[0];
    // The RAM read is registered. At each edge request the following byte.
    assign rd_addr=reading ? index+1'b1 : 11'd46;
    assign pop=streaming && ready && (last || size!=1266 || stop || arm);
    assign pixel_write=reading && accept && index>=66 && !arm && !stop;
    assign pixel_addr=base+(index-11'd66);

    always @(posedge clk) begin
        case (address)
            16'h24: read_data<={29'b0,control};
            16'h30: read_data<={13'b0,reading,armed,displayed,mask};
            16'h34: read_data<=shown;
            16'h38: read_data<=rejected;
            default: read_data<=0;
        endcase
        vs_d<=vsync;
        if (reset) begin
            control<=0; session<=0; expected<=0; mask<=0; armed<=0;
            reading<=0; displayed<=0; front<=0; mode<=0; vs_d<=1;
            started<=0; shown<=0; rejected<=0; accept<=0; index<=0;
            base<=0; fragment<=0; history<=0;
        end else begin
            if (write && address==16'h28) session<=wdata;
            if (set_mode) begin
                control<=wdata[2:0];
                if (wdata[0] && !streaming) begin shown<=0; rejected<=0; end
                if (stop) started<=0;
            end
            // The old front remains on screen until the next vertical blank.
            if (blank) begin
                if (!streaming || stop) mode<=stop ? wdata[1:0] : control[1:0];
                else if (complete && armed && !control[2] && !arm && !set_mode) begin
                    front<=!front;
                    displayed<=1;
                    armed<=0;
                    started<=1;
                    mode<=1;
                    shown<=shown+1'b1;
                end else if (!started) mode<=0;
            end
            if (arm || stop) begin
                expected<=wdata;
                armed<=arm;
                displayed<=0;
                reading<=0;
                mask<=0;
            end else if (streaming && ready) begin
                if (size!=1266) begin
                    rejected<=rejected+1'b1;
                    reading<=0;
                end else if (!reading) begin
                    reading<=1;
                    index<=46;
                    accept<=armed && !complete;
                end else begin
                    history<=field;
                    index<=index+1'b1;
                    case (index)
                        49: if (field!=32'h01280002) accept<=0; // v1, PIXELS, response
                        53: if (field!=session || !session) accept<=0;
                        57: if (field!=expected) accept<=0;
                        59: begin
                            if (field[15:4]!=0 || mask[data[3:0]]) accept<=0;
                            fragment<=data[3:0];
                            base<=data[3:0]*15'd1200;
                        end
                        61: if (field[15:0]!=16) accept<=0;
                        65: if (field!=32'h04b00000) accept<=0;
                        1265: begin
                            reading<=0;
                            if (accept) mask<=mask|bit_mask;
                            else rejected<=rejected+1'b1;
                        end
                    endcase
                end
            end
        end
    end
endmodule
