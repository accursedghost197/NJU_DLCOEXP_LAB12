`timescale 1ns/1ps
// Consumer of the verified media slot. Everything on this side of the
// ownership toggle runs at the pixel clock, including the MMIO strobes.
module frame_rx #(parameter HAS_DDR=0)(
    input wire clk, reset, vsync,
    input wire calibrated,drained,mem_fault,
    output wire hd_write,hd_arm,output wire [26:0] hd_addr,output reg [8:0] clip_count,
    output reg hd_visible,hd_full,wall_valid,wall_page,
    input wire [15:0] address, input wire write, input wire [31:0] wdata,
    output reg [31:0] read_data,
    input wire ready, input wire [10:0] size, input wire [7:0] data,
    output wire [10:0] rd_addr, output wire pop, streaming,
    output wire pixel_write, output wire [14:0] pixel_addr,
    output reg front, output reg [1:0] mode
);
    reg [5:0] control;
    reg loading_clip;
    wire [8:0] slot=9'd16+shown[8:0];
    reg [31:0] session, expected, shown, rejected;
    reg [479:0] mask;
    wire hd=HAS_DDR && control[3];
    wire full=control[4], wall=control[5];
    wire [10:0] packet_bytes=hd ? 1346 : 1266;
    wire [9:0] parts=hd ? (full ? 480 : 120) : 16;
    reg armed, displayed, vs_d, started;
    reg reading, accept;
    reg [10:0] index;
    reg [31:0] history;
    reg [8:0] fragment;
    reg [14:0] base;
    wire set_mode=write && address==16'h24;
    wire arm=write && address==16'h2c && streaming;
    wire stop=set_mode && !wdata[0];
    wire [31:0] field={history[23:0],data};
    wire complete=hd ? (full ? &mask : &mask[119:0]) : &mask[15:0];
    wire safe_to_swap=!hd || (calibrated && drained && !mem_fault);
    wire [10:0] offset=index-11'd66;
    wire last=reading && index==packet_bytes-1;
    wire blank=vs_d && !vsync;
    assign streaming=control[0];
    // The RAM read is registered. At each edge request the following byte.
    assign rd_addr=reading ? index+1'b1 : 11'd46;
    assign pop=streaming && ready && (last || size!=packet_bytes || stop || arm);
    wire store=reading && accept && index>=66 && !arm && !stop;
    assign pixel_write=store && !hd;
    assign hd_write=store && hd;
    assign hd_arm=arm && hd;
    // 1 MiB pages, 2048-byte slots. Every 1280-byte line is AXI 4K-safe.
    // 496 animation slots of 256 KiB above the four display pages.
    assign hd_addr=loading_clip ? {slot,fragment[6:0],offset} : {5'b0,wall,wall ? !wall_page : !front,fragment,offset};
    assign pixel_addr=base+(index-11'd66);

    always @(posedge clk) begin
        case (address)
            16'h24: read_data<={HAS_DDR && calibrated,HAS_DDR && mem_fault,wall_valid,14'b0,clip_count,control};
            16'h30: read_data<={13'b0,reading,armed,displayed,hd ? {16{complete}} : mask[15:0]};
            16'h34: read_data<=shown;
            16'h38: read_data<=rejected;
            default: read_data<=HAS_DDR && address[15:6]==2 && address[5:2]<15 ?
                mask[32*address[5:2] +: 32] : 0;
        endcase
        vs_d<=vsync;
        if (reset) begin
            hd_visible<=0; hd_full<=0; wall_valid<=0; wall_page<=0;
            loading_clip<=0; clip_count<=0; control<=0; session<=0; expected<=0; mask<=0; armed<=0;
            reading<=0; displayed<=0; front<=0; mode<=0; vs_d<=1;
            started<=0; shown<=0; rejected<=0; accept<=0; index<=0;
            base<=0; fragment<=0; history<=0;
        end else begin
            if (HAS_DDR && !calibrated) begin hd_visible<=0; wall_valid<=0; end
            if (HAS_DDR && !calibrated) clip_count<=0;
            if (write && address==16'h28) session<=wdata;
            if (set_mode) begin
                control<=HAS_DDR ? wdata[5:0] : {3'b0,wdata[2:0]};
                loading_clip<=HAS_DDR && wdata[7] && wdata[0] && wdata[3] && !wdata[4];
                if (wdata[9] || (wdata[7] && !streaming)) clip_count<=0;
                else if (wdata[8] && loading_clip && safe_to_swap && shown<=496)
                    clip_count<=shown[8:0];
                if (wdata[6]) wall_valid<=0;
                if (wdata[0] && !streaming) begin shown<=0; rejected<=0; end
                if (stop) started<=0;
            end
            // The old front remains on screen until the next vertical blank.
            if (blank) begin
                if (!streaming || stop) begin
                    mode<=stop ? wdata[1:0] : control[1:0];
                    hd_visible<=0;
                end
                else if (complete && safe_to_swap && armed && !control[2] && !arm && !set_mode) begin
                    if (loading_clip) begin
                        hd_visible<=0;
                    end else if (hd && wall) begin
                        wall_page<=!wall_page;
                        wall_valid<=1;
                    end else front<=!front;
                    hd_visible<=hd && !wall && !loading_clip;
                    hd_full<=full;
                    displayed<=1;
                    armed<=0;
                    started<=1;
                    mode<=hd && (wall || loading_clip) ? 0 : 1;
                    shown<=shown+1'b1;
                end else if (!started) begin mode<=0; hd_visible<=0; end
            end
            if (arm || stop) begin
                expected<=wdata;
                armed<=arm;
                displayed<=0;
                reading<=0;
                mask<=0;
            end else if (streaming && ready) begin
                if (size!=packet_bytes) begin
                    rejected<=rejected+1'b1;
                    reading<=0;
                end else if (!reading) begin
                    reading<=1;
                    index<=46;
                    accept<=armed && !complete && (!loading_clip || shown<496);
                end else begin
                    history<=field;
                    index<=index+1'b1;
                    case (index)
                        49: if (field!=32'h01280002) accept<=0; // v1, PIXELS, response
                        53: if (field!=session || !session) accept<=0;
                        57: if (field!=expected) accept<=0;
                        59: begin
                            if (field[15:0]>=parts || mask[field[8:0]]) accept<=0;
                            fragment<=field[8:0];
                            base<=data[3:0]*15'd1200;
                        end
                        61: if (field[15:0]!=parts) accept<=0;
                        65: if (field!=(hd ? 32'h05000000 : 32'h04b00000)) accept<=0;
                        1265,1345: if (last) begin
                            reading<=0;
                            if (accept) mask[fragment]<=1;
                            else rejected<=rejected+1'b1;
                        end
                    endcase
                end
            end
        end
    end
endmodule
