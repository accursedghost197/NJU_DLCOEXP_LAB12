`timescale 1ns/1ps
module lab12_top #(parameter integer TIMER_HZ = 25000000, WATCHDOG=125000000)(
`ifdef MYOS_DDR
    inout wire [15:0] ddr2_dq, inout wire [1:0] ddr2_dqs_p,ddr2_dqs_n,
    output wire [12:0] ddr2_addr,output wire [2:0] ddr2_ba,
    output wire ddr2_ras_n,ddr2_cas_n,ddr2_we_n,
    output wire [0:0] ddr2_ck_p,ddr2_ck_n,ddr2_cke,ddr2_cs_n,ddr2_odt,
    output wire [1:0] ddr2_dm,
`endif
    input wire CLK100MHZ, PS2_CLK, PS2_DATA,
    input wire [15:0] SW,
    input wire BTNC,BTNU,BTND,BTNL,BTNR,
    output wire [15:0] LED,
    output wire [7:0] AN,
    output wire [6:0] SEG,
    output wire DP,
    output wire [3:0] VGA_R, VGA_G, VGA_B,
    output wire AUD_PWM, AUD_SD,
    output wire VGA_HS, VGA_VS,
    output wire ETH_REFCLK, ETH_RSTN, ETH_MDC, ETH_TXEN,
    output wire [1:0] ETH_TXD, inout wire ETH_MDIO,
    input wire ETH_CRSDV, ETH_RXERR, input wire [1:0] ETH_RXD
);
    reg [1:0] divider = 0;
    always @(posedge CLK100MHZ) divider <= divider + 1'b1;
    wire clk;
    BUFG pixel_buf(.I(divider[1]), .O(clk));
    (* ASYNC_REG = "TRUE" *) reg [2:0] reset_pipe = 3'b111;
    // The divider runs continuously. Synchronize both switch edges before driving BRAM controls.
    always @(posedge clk) reset_pipe <= {reset_pipe[1:0],SW[0]};
    (* ASYNC_REG = "TRUE" *) reg [1:0] auto_pipe = 0;
    always @(posedge clk) auto_pipe<={auto_pipe[0],SW[1]};
    wire reset = reset_pipe[2];

    wire [31:0] pc, instruction, address, write_data, read_data, ram_read, seconds;
    wire [2:0] memop;
    wire store, ram_write, screen_write, first_write, cursor_write, key_pop, key_ready;
    wire [15:0] key_data;
    wire [31:0] key_drops, millis, screen_read, net_read;
    wire net_write, eth_clk, link, full100, drive, mdo;
    BUFG eth_buf(.I(divider[0]),.O(eth_clk));
    ODDR #(.DDR_CLK_EDGE("SAME_EDGE")) forward_clock(
        .C(eth_clk),.CE(1'b1),.D1(1'b1),.D2(1'b0),.R(1'b0),.S(1'b0),.Q(ETH_REFCLK));
    (* ASYNC_REG="TRUE" *) reg [2:0] eth_pipe=7;
    always @(posedge eth_clk) eth_pipe<={eth_pipe[1:0],SW[0]};
    wire eth_reset=eth_pipe[2];
    assign ETH_MDIO=drive ? mdo:1'bz;
    phy_status phy(.clk(eth_clk),.reset(eth_reset),.mdi(ETH_MDIO),
        .rst_n(ETH_RSTN),.mdc(ETH_MDC),.mdo(mdo),.drive(drive),.link(link),.full100(full100));
    (* IOB="TRUE" *) reg crs, rxerr;
    (* IOB="TRUE" *) reg [1:0] rxd;
    always @(posedge eth_clk) begin
        crs<=ETH_CRSDV; rxerr<=ETH_RXERR; rxd<=ETH_RXD;
    end
    wire pixel_write, front;
    wire [14:0] pixel_addr;
    wire [7:0] pixel;
    wire [1:0] mode;
    wire calibrated,drained,mem_fault,hd_write,hd_visible,hd_full,wall_valid,wall_page,hd_arm;
    wire [26:0] hd_addr;
    wire [8:0] clip_count,clip_slot;
    wire [12:0] clip_sprite;
`ifdef MYOS_DDR
    localparam HAS_DDR=1;
`else
    localparam HAS_DDR=0;
    assign calibrated=0;
    assign drained=1;
    assign mem_fault=0;
`endif
    net_mmio #(.HAS_DDR(HAS_DDR)) network(
        .calibrated(calibrated),.drained(drained),.mem_fault(mem_fault),.hd_arm(hd_arm),
        .hd_write(hd_write),.hd_visible(hd_visible),.hd_full(hd_full),
        .wall_valid(wall_valid),.wall_page(wall_page),.clip_count(clip_count),.hd_addr(hd_addr),.vsync(VGA_VS),.pixel_write(pixel_write),.front(front),
        .pixel_addr(pixel_addr),.pixel(pixel),.mode(mode),.clk(clk),.reset(reset),.eth_clk(eth_clk),.eth_reset(eth_reset),
        .link(link),.full100(full100),.crs(crs),.rxerr(rxerr),.rxd(rxd),
        .txen(ETH_TXEN),.txd(ETH_TXD),.address(address[15:0]),.write(net_write),
        .wdata(write_data),.rdata(net_read));
    wire [3:0] lanes;
    wire [31:0] aligned;
    wire running, loading, cpu_reset, app_write, code_write, load, fetch_error, fetch_fault;
    wire [15:0] text_bytes;
    wire [31:0] boot_pc, loader_read, code_read;
    wire io_allowed, invalid_fetch, first_fetch;
    wire [31:0] io_read;
    wire [15:0] panel_leds,level_leds;
    wire player,sample_token;
    wire [7:0] pcm;
    reg [15:0] elapsed;
    // Both LED data sources use the pixel clock. Register the selection
    // here as well so there is no combinational path from the audio clock.
    reg show_level;
    always @(posedge clk) show_level<=!reset && player;
    assign LED=show_level ? level_leds : panel_leds;
    board_io #(.MS(TIMER_HZ/1000)) panel(
        .clk(clk),.reset(reset),.switches(SW),.buttons({BTNR,BTNL,BTND,BTNU,BTNC}),
        .store(store),.load(load),.memop(memop),.address(address),.wdata(write_data),
        .millis(millis),.allowed(io_allowed),.rdata(io_read),
        .leds(panel_leds),.player(player),.elapsed(elapsed),.an(AN),.seg(SEG),.dp(DP));
    // Give the synchronous CPU reset sequencer one cycle of notice after
    // two synchronizer stages. The third stage holds reset through release.
    app_loader #(.WATCHDOG(WATCHDOG)) loader(
        .clk(clk),.reset(reset_pipe[1] || reset),.auto_switch(auto_pipe[1]),.io_allowed(io_allowed),.store(store),.load(load),
        .fetch_fault(fetch_fault),.address(address),.write_data(write_data),.memop(memop),
        .running(running),.loading(loading),.text_bytes(text_bytes),.cpu_reset(cpu_reset),.first_fetch(first_fetch),
        .boot_pc(boot_pc),.read_data(loader_read));
    wire [255:0] trace_sample;
    // Reserve a non-valid IF code so an out-of-bank PC cannot alias ROM.
    wire [15:0] trace_if=invalid_fetch ? 16'h7fff : trace_sample[15:0];
    wire [31:0] trace_read;
    pipeline_trace history(.clk(clk),.reset(reset),.cpu_reset(cpu_reset && !first_fetch),.running(running),
        .sample({trace_sample[255:16],trace_if}),.address(address),.wdata(write_data),
        .write(store && memop==2),.read_data(trace_read));
    wire [6:0] perf_events;
    wire [31:0] perf_read;
    perf_mmio counters(.clk(clk),.reset(reset),.enable(!cpu_reset),
        .events(perf_events),.address(address[5:2]),.read_data(perf_read),
        .capture(store && !cpu_reset && !running && memop==2 &&
                 address[31:6]==26'h0010004 && address[4:0]==0));
    rv32ip #(.SYNC_MEMORY_RESET(1)) cpu(
        .clock(clk), .reset(cpu_reset), .boot_pc(boot_pc), .imem_fault(fetch_error),
        .fetch_fault(fetch_fault),.dmemre(load), .imemaddr(pc), .imemdataout(instruction), .imemclk(),
        .dmemaddr(address), .dmemdataout(read_data), .dmemdatain(write_data),
        .dmemrdclk(), .dmemwrclk(), .dmemop(memop), .dmemwe(store), .dbgdata(), .perf_events(perf_events),.trace_sample(trace_sample));
    // The pipeline advances on the falling edge. Both RAM and MMIO sample on the rising edge.
    lab12_memory memory(.clk(clk), .running(running), .app_write(app_write),
        .code_write(code_write), .code_read(code_read), .text_bytes(text_bytes),
        .fetch_error(fetch_error), .invalid_fetch(invalid_fetch), .pc(pc), .address(address), .aligned(aligned), .lanes(lanes),
        .memop(memop), .ram_write(ram_write), .instruction(instruction), .ram_read(ram_read));
    wire [1:0] music_status;
    wire music_active, music_write;
    wire [11:0] music_addr;
    wire [15:0] music_data, music_cursor;
    // The player publishes four BCD digits in its existing elapsed-time cells.
    // Read only the private audio plane, and never alter user I/O registers.
    assign player=music_active && (music_cursor==16'hc001 || music_cursor==16'hc002);
    always @(posedge eth_clk)
        if (eth_reset || !music_active) elapsed<=0;
        else if (music_write && music_data[7:4]==4'h3)
            case(music_addr)
                19*128+13: elapsed[15:12]<=music_data[3:0];
                19*128+14: elapsed[11:8]<=music_data[3:0];
                19*128+16: elapsed[7:4]<=music_data[3:0];
                19*128+17: elapsed[3:0]<=music_data[3:0];
            endcase
    music_system music(.pcm(pcm),.sample_token(sample_token),.clk(eth_clk),.reset(eth_reset),.host_clk(clk),.host_reset(reset),
        .host_write(store && !running && !cpu_reset && memop==2),.enable(SW[15]),
        .host_addr(address),.host_data(write_data),.status(music_status),
        .active(music_active),.pwm(AUD_PWM),.sd(AUD_SD),.cell_write(music_write),
        .cell_addr(music_addr),.cell_data(music_data),.cursor(music_cursor));
    lab12_mmio bus(.music_status(music_status),.clk(clk), .reset(cpu_reset), .running(running),.loading(loading),
        .app_write(app_write),.code_write(code_write),.loader_read(loader_read),.code_read(code_read), .store(store), .address(address),
        .ram_read(ram_read), .write_data(write_data), .aligned(aligned), .lanes(lanes),
        .seconds(seconds), .memop(memop), .key_ready(key_ready),
        .key_data(key_data),.key_drops(key_drops),.millis(millis),.screen_read(screen_read),
        .net_write(net_write),.net_read(net_read),.perf_read(perf_read),.trace_read(trace_read),.io_read(io_read),.io_allowed(io_allowed), .ram_write(ram_write), .screen_write(screen_write),
        .first_write(first_write), .cursor_write(cursor_write), .key_pop(key_pop), .cpu_read(read_data));
    keyboard_mmio keyboard(.clk(clk), .reset(reset || running), .ps2_clk(PS2_CLK), .ps2_data(PS2_DATA),
        .pop(key_pop), .ready(key_ready), .data(key_data),.drops(key_drops));
    timer_mmio #(.CLOCK_HZ(TIMER_HZ)) timer(.clk(clk), .reset(reset), .seconds(seconds),.millis(millis));

    wire [9:0] x,y;
    wire valid;
    wire [11:0] rgb,text_rgb;
    wire cover;
    wire [11:0] plot;
    music_scope scope(.clk(clk),.reset(reset),.player(player),.wave(music_cursor[1]),
        .token(sample_token),.pcm(pcm),.x(x),.y(y),.cover(cover),.color(plot),.meter(level_leds));
    wire [11:0] base_rgb;
`ifdef MYOS_DDR
    wire [11:0] hd_rgb;
    wire ui,ui_reset,calib,ref_clk,ref_raw,fb,feedback,locked;
    wire [26:0] awaddr,araddr;
    wire [7:0] arlen;
    wire awvalid,awready,wvalid,wready,wlast,bvalid,arvalid,arready,rvalid,rlast;
    wire [127:0] wdata,rdata;
    wire [1:0] bresp,rresp;
    MMCME2_BASE #(.CLKIN1_PERIOD(10.0),.CLKFBOUT_MULT_F(10.0),.CLKOUT0_DIVIDE_F(5.0))
        ref_mmcm(.CLKIN1(CLK100MHZ),.CLKFBOUT(fb),.CLKFBIN(feedback),.CLKOUT0(ref_raw),
                 .LOCKED(locked),.PWRDWN(1'b0),.RST(1'b0));
    BUFG ref_feedback(.I(fb),.O(feedback));
    BUFG ref_buf(.I(ref_raw),.O(ref_clk));
    myos_ddr controller(
        .ddr2_dq(ddr2_dq),.ddr2_dqs_n(ddr2_dqs_n),.ddr2_dqs_p(ddr2_dqs_p),
        .ddr2_addr(ddr2_addr),.ddr2_ba(ddr2_ba),.ddr2_ras_n(ddr2_ras_n),
        .ddr2_cas_n(ddr2_cas_n),.ddr2_we_n(ddr2_we_n),.ddr2_ck_p(ddr2_ck_p),
        .ddr2_ck_n(ddr2_ck_n),.ddr2_cke(ddr2_cke),.ddr2_cs_n(ddr2_cs_n),
        .ddr2_dm(ddr2_dm),.ddr2_odt(ddr2_odt),.sys_clk_i(CLK100MHZ),.clk_ref_i(ref_clk),
        .sys_rst(!reset && locked),.ui_clk(ui),.ui_clk_sync_rst(ui_reset),
        .init_calib_complete(calib),.aresetn(!ui_reset),
        .app_sr_req(1'b0),.app_ref_req(1'b0),.app_zq_req(1'b0),
        .s_axi_awaddr(awaddr),.s_axi_awlen(8'd79),.s_axi_awid(4'd0),.s_axi_awsize(3'd4),
        .s_axi_awburst(2'd1),.s_axi_awcache(4'd0),.s_axi_awlock(1'b0),.s_axi_awprot(3'd0),
        .s_axi_awqos(4'd0),.s_axi_awvalid(awvalid),.s_axi_awready(awready),
        .s_axi_wdata(wdata),.s_axi_wstrb(16'hffff),.s_axi_wlast(wlast),
        .s_axi_wvalid(wvalid),.s_axi_wready(wready),.s_axi_bvalid(bvalid),
        .s_axi_bready(1'b1),.s_axi_bresp(bresp),
        .s_axi_araddr(araddr),.s_axi_arlen(arlen),.s_axi_arid(4'd0),.s_axi_arsize(3'd4),
        .s_axi_arburst(2'd1),.s_axi_arcache(4'd0),.s_axi_arlock(1'b0),.s_axi_arprot(3'd0),
        .s_axi_arqos(4'd0),.s_axi_arvalid(arvalid),.s_axi_arready(arready),
        .s_axi_rvalid(rvalid),.s_axi_rresp(rresp),.s_axi_rready(1'b1),.s_axi_rlast(rlast),.s_axi_rdata(rdata));
    video_dma dma(.clk(clk),.reset(reset),.valid(valid),.vsync(VGA_VS),.x(x),.y(y),
        .clip_slot(clip_slot),.sprite(clip_sprite),.arm(hd_arm),.store(hd_write),.byte_addr(hd_addr),.data(pixel),.active(hd_visible),
        .full(hd_full),.front(front),.wall_valid(wall_valid),.wall_page(wall_page),
        .ready(calibrated),.drained(drained),.fault(mem_fault),.rgb(hd_rgb),
        .ui(ui),.ui_reset(ui_reset),.calib(calib),
        .awaddr(awaddr),.awvalid(awvalid),.awready(awready),.wdata(wdata),.wlast(wlast),
        .wvalid(wvalid),.wready(wready),.bvalid(bvalid),.bresp(bresp),
        .araddr(araddr),.arlen(arlen),.arvalid(arvalid),.arready(arready),.rdata(rdata),
        .rvalid(rvalid),.rlast(rlast),.rresp(rresp));
    assign rgb=hd_visible && calibrated && !mem_fault ? hd_rgb : base_rgb;
`else
    assign rgb=base_rgb;
`endif
    vga_mmio screen(
`ifdef MYOS_DDR
        .clip_count(calibrated && !mem_fault ? clip_count : 9'd0),
        .clip_slot(clip_slot),.clip_sprite(clip_sprite),
        .wall_valid(wall_valid && !mem_fault && calibrated && !hd_visible),.wall_rgb(hd_rgb),
`endif
        .skip(key_ready || auto_pipe[1] || running || loading || music_active),.link(link),.music_clk(eth_clk),.music_active(music_active),.music_write(music_write),
        .music_addr(music_addr),.music_data(music_data),.music_cursor(music_cursor),
        .clk(clk), .reset(reset), .valid(valid), .x(x), .y(y),
        .theme_write(store && !cpu_reset && !running && memop==2 && address==32'h00208008),
        .screen_write(screen_write), .first_write(first_write), .cursor_write(cursor_write),
        .address(address[14:0]), .write_data(write_data), .lanes(lanes), .aligned(aligned), .rgb(text_rgb),.read_pair(screen_read));
    media_scanout display(.clk(clk),.x(x),.y(y),.pixel_write(pixel_write),
        .pixel_addr(pixel_addr),.pixel(pixel),.front(front),.mode(mode),
        .text_rgb(cover ? plot : text_rgb),.rgb(base_rgb));
    vga_ctrl vga(.pclk(clk), .reset(reset), .vga_data(rgb), .h_addr(x), .v_addr(y),
        .hsync(VGA_HS), .vsync(VGA_VS), .valid(valid), .vga_r(VGA_R), .vga_g(VGA_G), .vga_b(VGA_B));
endmodule
