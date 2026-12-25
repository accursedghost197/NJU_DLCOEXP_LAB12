`timescale 1ns/1ps
// CPU and MAC each own a port. A toggle transfers ownership only after
// the entire frame has been stored. Data/length remain stable until ACK.
module net_mmio #(parameter HAS_DDR=0)(
    input wire clk, reset, eth_clk, eth_reset, link, full100, vsync,
    input wire calibrated,drained,mem_fault,
    output wire hd_write,hd_visible,hd_full,wall_valid,wall_page,hd_arm,
    output wire [26:0] hd_addr,output wire [8:0] clip_count,
    output wire pixel_write, front, output wire [14:0] pixel_addr,
    output wire [7:0] pixel, output wire [1:0] mode,
    input wire crs, rxerr, input wire [1:0] rxd,
    output wire txen, output wire [1:0] txd,
    input wire [15:0] address, input wire write,
    input wire [31:0] wdata, output wire [31:0] rdata
);
    reg rx_offer, rx_ack, tx_offer, tx_ack, media_offer, media_ack;
    (* ASYNC_REG="TRUE" *) reg [1:0] rx_sync, ack_sync, tx_sync, done_sync,
                                  media_sync, media_ack_sync, link_sync, speed_sync;
    reg [10:0] tx_length, rx_length, media_length;
    reg [31:0] errors, drops, rx_bytes, tx_bytes;
    reg [31:0] control;
    reg [7:0] rx_data, media_data, tx_byte;
    (* ram_style="block" *) reg [7:0] rx_ram[0:2047], tx_ram[0:2047], media_ram[0:2047];
    wire ready=rx_sync[1]!=rx_ack;
    wire media_ready=media_sync[1]!=media_ack;
    wire streaming, media_pop;
    wire [10:0] media_addr;
    wire [31:0] media_control;
    reg media_select;
    assign pixel=media_data;
    frame_rx #(.HAS_DDR(HAS_DDR)) frames(
        .calibrated(calibrated),.drained(drained),.mem_fault(mem_fault),.hd_arm(hd_arm),
        .hd_write(hd_write),.hd_visible(hd_visible),.hd_full(hd_full),
        .wall_valid(wall_valid),.wall_page(wall_page),.clip_count(clip_count),.hd_addr(hd_addr),.clk(clk),.reset(reset),.vsync(vsync),.address(address),
        .write(write),.wdata(wdata),.read_data(media_control),.ready(media_ready),
        .size(media_length),.data(media_data),.rd_addr(media_addr),.pop(media_pop),
        .streaming(streaming),.pixel_write(pixel_write),.pixel_addr(pixel_addr),
        .front(front),.mode(mode));
    wire busy=tx_offer!=done_sync[1];
    wire [10:0] rx_index, tx_index;
    wire [7:0] rx_byte;
    wire rx_write, rx_good, rx_bad, tx_done;
    wire rx_free=ack_sync[1]==rx_offer;
    wire media_free=media_ack_sync[1]==media_offer;
    wire enabled=link && full100;
    rmii_mac mac(.clk(eth_clk),.reset(eth_reset),.enable(enabled),
        .crs(crs),.rxerr(rxerr),.rxd(rxd),.txen(txen),.txd(txd),
        .rx_write(rx_write),.rx_byte(rx_byte),.rx_index(rx_index),
        .rx_good(rx_good),.rx_bad(rx_bad),.tx_request(tx_sync[1]!=tx_ack),
        .tx_length(tx_length),.tx_index(tx_index),.tx_byte(tx_byte),.tx_done(tx_done));

    // Snapshot the availability at byte zero. A POP halfway through a
    // packet must never expose a partially overwritten slot.
    reg accept, accept_media;
    reg [15:0] ether_type, port;
    wire media=ether_type==16'h0800 && port==4013;
    wire [10:0] size=rx_index-4;
    wire media_valid;
    media_guard guard(.clk(eth_clk),.store(rx_write),.index(rx_index),
        .data(rx_byte),.size(size),.valid(media_valid));
    always @(posedge eth_clk) begin
        if (eth_reset) begin
            ack_sync<=0; tx_sync<=0; media_ack_sync<=0;
            tx_ack<=0; rx_offer<=0; media_offer<=0;
            errors<=0; drops<=0; rx_bytes<=0; tx_bytes<=0; rx_length<=0; media_length<=0;
        end else begin
            ack_sync<={ack_sync[0],rx_ack};
            media_ack_sync<={media_ack_sync[0],media_ack};
            tx_sync<={tx_sync[0],tx_offer};
            if (tx_done) begin
                tx_ack<=tx_sync[1];
                // Dropping link also acknowledges TX, without sending FCS.
                // Only a completed frame has txen high. Index includes padding.
                if (txen) tx_bytes<=tx_bytes+tx_index;
            end
            if (rx_write) case (rx_index)
                0: begin accept<=rx_free; accept_media<=media_free; end
                12: ether_type[15:8]<=rx_byte;
                13: ether_type[7:0]<=rx_byte;
                36: port[15:8]<=rx_byte;
                37: port[7:0]<=rx_byte;
            endcase
            if (rx_bad) errors<=errors+1'b1;
            if (rx_good) begin
                rx_bytes<=rx_bytes+size;
                if (media && !media_valid) errors<=errors+1'b1;
                else if (media && accept_media) begin
                    media_offer<=!media_offer; media_length<=size;
                end else if (!media && accept) begin
                    rx_offer<=!rx_offer; rx_length<=size;
                end else drops<=drops+1'b1;
            end
        end
    end
    always @(posedge eth_clk) begin
        if (rx_write && (rx_index==0 ? rx_free:accept) && (rx_index<38 || !media))
            rx_ram[rx_index]<=rx_byte;
        if (rx_write && (rx_index==0 ? media_free:accept_media) && (rx_index<38 || media))
            media_ram[rx_index]<=rx_byte;
        tx_byte<=tx_ram[tx_index];
    end
    reg [4:0] window;
    always @(posedge clk) begin
        window<=address[15:11];
        rx_data<=rx_ram[address[10:0]];
        media_select<=(address>=16'h24 && address<=16'h38) || (HAS_DDR && address[15:6]==10'd2);
        media_data<=media_ram[streaming ? media_addr : address[10:0]];
        if (write && address[15:11]==4 && !busy) tx_ram[address[10:0]]<=wdata[7:0];
    end
    // Both clocks are synchronous derivatives of CLK100MHZ. The two
    // diagnostic counters are sampled on timed paths (no false paths).
    always @(posedge clk) begin
        if (reset) begin
            rx_ack<=0; tx_offer<=0; media_ack<=0;
            rx_sync<=0; done_sync<=0; media_sync<=0;
            link_sync<=0; speed_sync<=0; tx_length<=0;
        end else begin
            rx_sync<={rx_sync[0],rx_offer};
            done_sync<={done_sync[0],tx_ack};
            media_sync<={media_sync[0],media_offer};
            link_sync<={link_sync[0],link};
            speed_sync<={speed_sync[0],full100};
            if (media_pop) media_ack<=media_sync[1];
            if (write) case(address)
                8: if (ready) rx_ack<=rx_sync[1];
                12: if (!busy) tx_length<=(wdata<=1514) ? wdata[10:0] : 0;
                16: if (!busy && tx_length>=14) tx_offer<=!tx_offer;
                32: if (media_ready && !streaming) media_ack<=media_sync[1];
            endcase
        end
        case(address)
            0: control<={27'b0,(media_ready && !streaming),busy,ready,speed_sync[1],link_sync[1]};
            4: control<={21'b0,rx_length};
            20: control<=errors;
            24: control<=drops;
            60: control<=rx_bytes;
            64: control<=tx_bytes;
            28: control<={21'b0,media_length};
            default: control<=0;
        endcase
    end
    assign rdata=media_select ? media_control : window==2 ? {24'b0,rx_data} :
                 window==6 ? {24'b0,media_data} : control;
endmodule
