`timescale 1ns/1ps
// Isolated audio SoC. Both clocks are divided from CLK100MHZ and constrained
// as related clocks. Hold each mailbox payload until its toggle is echoed.
module music_system(
    input wire clk, reset, host_clk, host_reset, host_write, enable,
    input wire [31:0] host_addr, host_data,
    output wire [1:0] status,
    output wire active, pwm, output reg sd,
    output reg sample_token, output reg [7:0] pcm,
    output wire cell_write, output wire [11:0] cell_addr,
    output wire [15:0] cell_data, output reg [15:0] cursor
);
    reg request, done, key_token, consumed;
    reg [7:0] key;
    assign active = request != done;
    wire pending = key_token != consumed;
    assign status = {pending,active};
    always @(posedge host_clk) begin
        if (host_reset) begin
            request <= 0;
            key_token <= 0;
            key <= 0;
        end else if (host_write) begin
            if (host_addr == 32'h00900000 && !active) request <= ~request;
            if (host_addr == 32'h00900004 && active && !pending) begin
                key_token <= ~key_token;
                key <= host_data[7:0];
            end
        end
    end

    wire [31:0] pc, instruction, address, wdata, rdata, ram_read;
    wire [2:0] op;
    wire store;
    audio_rv32im #(.SYNC_MEMORY_RESET(1)) cpu(
        .clock(clk),.reset(reset),.imemaddr(pc),.imemdataout(instruction),.imemclk(),
        .dmemaddr(address),.dmemdataout(rdata),.dmemdatain(wdata),.dmemrdclk(),
        .dmemwrclk(),.dmemop(op),.dmemwe(store),.dbgdata());
    wire ram = address[31:17] == (32'h00100000 >> 17);
    wire write = store && !reset;
    wire word_write = write && op == 2;
    wire [3:0] lanes = op == 0 ? (4'b0001 << address[1:0]) :
                       op == 1 ? (address[1] ? 4'b1100 : 4'b0011) : 4'b1111;
    wire [31:0] aligned = op == 0 ? {4{wdata[7:0]}} :
                          op == 1 ? {2{wdata[15:0]}} : wdata;
    audio_memory memory(.clk(clk),.pc(pc),.address(address),.aligned(aligned),
        .lanes(lanes),.memop(op),.ram_write(write && ram),
        .instruction(instruction),.ram_read(ram_read));

    wire sample_write = word_write && address == 32'h00500000;
    // The related 25 MHz display clock sees each stable sample for ~1134 clocks.
    always @(posedge clk) begin
        if (reset) begin sample_token<=0; pcm<=128; end
        else if (sample_write) begin sample_token<=~sample_token; pcm<=wdata[7:0]; end
    end
    wire ready;
    audio_mmio audio(.clk(clk),.reset(reset),.sample_write(sample_write),
        .ready_clear(1'b0),.sample(wdata[7:0]),.ready(ready),.pwm(pwm));
    assign cell_write = write && op == 1 && address[31:13] == (32'h00200000 >> 13);
    assign cell_addr = address[12:1];
    assign cell_data = wdata[15:0];
    reg selected_ram;
    reg [31:0] peripheral;
    assign rdata = selected_ram ? ram_read : peripheral;
    (* ASYNC_REG="TRUE" *) reg [1:0] amp;
    always @(posedge clk) begin
        amp <= {amp[0],enable};
        sd <= !reset && active && amp[1];
        if (reset) begin
            done <= 0;
            consumed <= 0;
            cursor <= 16'hc000;
        end else begin
            if (!active || (word_write && address == 32'h00300008)) consumed <= key_token;
            // A direct Ctrl+C from the player can leave the hidden cursor
            // selecting the plot. Clear it before the next session opens.
            if (word_write && address == 32'h0030000c) begin
                done <= request;
                cursor <= 16'hc000;
            end
            if (word_write && address == 32'h00208004) cursor <= wdata[15:0];
        end
        selected_ram <= ram;
        case (address)
            32'h00300000: peripheral <= {31'b0,pending};
            32'h00300004: peripheral <= {24'b0,key};
            32'h0030000c: peripheral <= {31'b0,active};
            32'h00500004: peripheral <= {31'b0,ready};
            default: peripheral <= 0;
        endcase
    end
endmodule
