`timescale 1ns/1ps
// Pixel clock owns the media packet and VGA. Only request/ack toggles and
// stable bundled metadata cross to the controller. Data crosses via dual-port RAM.
module video_dma(
    input wire clk,reset,valid,vsync,
    input wire [9:0] x,y,
    input wire arm,store,input wire [26:0] byte_addr,input wire [7:0] data,
    input wire [8:0] clip_slot,output reg [12:0] sprite,
    input wire active,full,front,wall_valid,wall_page,
    output wire ready,drained,fault,output reg [11:0] rgb,
    input wire ui,ui_reset,calib,
    output reg [26:0] awaddr, output reg awvalid,input wire awready,
    output reg [127:0] wdata,output reg wvalid,output wire wlast,input wire wready,
    input wire bvalid,input wire [1:0] bresp,
    output reg [26:0] araddr,output reg [7:0] arlen,output reg arvalid,input wire arready,
    input wire [127:0] rdata,input wire rvalid,rlast,input wire [1:0] rresp
);
    reg wreq,rreq,wack,rack,bad;
    (* ASYNC_REG="TRUE" *) reg [1:0] calibrated,write_done,read_done,bus_error;
    (* ASYNC_REG="TRUE" *) reg [2:0] wr_sync,rd_sync;
    reg [15:0] write_slot;
    reg [26:0] read_base;
    reg read_bank,read_full;
    reg overflow,underflow;
    assign ready=calibrated[1];
    assign drained=wreq==write_done[1];
    assign fault=overflow || underflow || bus_error[1];
    wire busy=rreq!=read_done[1];
    always @(posedge clk) begin
        if (reset) begin
            calibrated<=0; write_done<=0; read_done<=0; bus_error<=0;
        end else begin
            calibrated<={calibrated[0],calib && !ui_reset};
            write_done<={write_done[0],wack}; read_done<={read_done[0],rack};
            bus_error<={bus_error[0],bad};
        end
    end

    // One validated datagram = one aligned, 80-beat AXI write. The next
    // packet cannot overwrite the staging RAM before the B response.
    (* ram_style="block" *) reg [127:0] packet[0:79];
    reg [119:0] partial;
    always @(posedge clk) begin
        if (reset || !ready) begin wreq<=0; overflow<=0; end
        else if (arm) overflow<=!drained;
        else if (store) begin
            if (!drained) overflow<=1;
            partial<={data,partial[119:8]};
            if (byte_addr[10:0]==1279 && drained && !overflow) begin
                write_slot<=byte_addr[26:11]; wreq<=!wreq;
            end
        end
    end
    always @(posedge clk)
        if (store && &byte_addr[3:0] && drained)
            packet[byte_addr[10:4]]<={data,partial};

    // Request row zero on the rising edge of VS (after page flip). Read
    // line N+1 while scanning line N. Small frames pack two rows per slot.
    reg vs_d,small_frame;
    wire [8:0] next_y=valid ? y[8:0]+1'b1 : 9'd0;
    wire use_full=!active || full;
    wire [1:0] page=active ? {1'b0,front} : {1'b1,wall_page};
    // A second burst during each relevant line feeds the transparent overlay.
    wire [8:0] row=next_y-9'd208;
    wire overlay=valid && x==300 && !active && clip_slot!=0 && next_y>=208 && next_y<448;
    wire fetch=(!vs_d && vsync) || (valid && x==0 && y<479);
    always @(posedge clk) begin
        vs_d<=vsync;
        if (reset || !ready) begin
            rreq<=0; underflow<=0; small_frame<=0;
        end else begin
            if (arm) underflow<=0;
            if (!vs_d && vsync) small_frame<=active && !full;
            if (overlay) begin
                if (busy) underflow<=1;
                else begin
                    read_bank<=next_y[0]; read_full<=0;
                    read_base<={clip_slot,row[7:1],row[0] ? 11'd640 : 11'd0};
                    rreq<=!rreq;
                end
            end else if (fetch && (active || wall_valid)) begin
                if (busy) underflow<=1;
                else begin
                    read_bank<=next_y[0]; read_full<=use_full;
                    read_base<=use_full ? {page,next_y,11'd0} :
                        {page,2'b0,next_y[8:2],next_y[1] ? 11'd640 : 11'd0};
                    rreq<=!rreq;
                end
            end
        end
    end
    (* ram_style="block" *) reg [127:0] lines[0:255];
    // Only the first 256 pixels of each 320-pixel row are visible.
    (* ram_style="distributed" *) reg [127:0] sprites[0:63];
    reg [127:0] sprite_d;
    reg box_d;
    wire sprite_read=|araddr[26:22];
    reg [127:0] word_d;
    reg [2:0] lane;
    always @(posedge clk) begin
        sprite_d<=sprites[{y[0],x[7:3]}];
        box_d<=valid && x>=384 && y>=208 && y<448;
        sprite<=box_d ? sprite_d[lane*16 +: 13] : 0;
        word_d<=lines[{y[0],small_frame ? {1'b0,x[9:4]} : x[9:3]}];
        lane<=small_frame ? x[3:1] : x[2:0];
        rgb<=word_d[lane*16 +: 12];
    end
    reg [6:0] wi,ri;
    reg sending,reading,bank;
    wire accept=wvalid && wready;
    assign wlast=wi==79;
    always @(posedge ui) begin
        if (rvalid && reading && sprite_read && ri<32) sprites[{bank,ri[4:0]}]<=rdata;
        if (rvalid && reading && !sprite_read) lines[{bank,ri}]<=rdata;
        if (wi<79 || !accept) wdata<=packet[wi+accept];
    end
    always @(posedge ui) begin
        if (ui_reset || !calib) begin
            wr_sync<=0; rd_sync<=0; bad<=0;
            awvalid<=0; arvalid<=0; wvalid<=0;
            sending<=0; reading<=0; wi<=0; ri<=0; wack<=0; rack<=0;
        end else begin
            wr_sync<={wr_sync[1:0],wreq}; rd_sync<={rd_sync[1:0],rreq};
            if (!sending && wr_sync[2]!=wack) begin
                sending<=1; awaddr<={write_slot,11'b0}; awvalid<=1;
            end
            if (awvalid && awready) begin awvalid<=0; wvalid<=1; end
            if (accept) begin
                if (wlast) begin wvalid<=0; wi<=0; end
                else wi<=wi+1'b1;
            end
            if (bvalid && sending) begin
                if (|bresp) bad<=1;
                wack<=wr_sync[2]; sending<=0;
            end
            if (!reading && rd_sync[2]!=rack) begin
                reading<=1; bank<=read_bank; araddr<=read_base;
                arlen<=read_full ? 79 : 39; arvalid<=1; ri<=0;
            end
            if (arvalid && arready) arvalid<=0;
            if (reading && rvalid) begin
                ri<=ri+1'b1;
                if (|rresp || rlast!=(ri==arlen)) bad<=1;
                if (rlast) begin reading<=0; rack<=rd_sync[2]; end
            end
        end
    end
endmodule
