`timescale 1ns/1ps
module lab12_mmio(
    input wire clk, reset, store, running, loading,
    input wire [31:0] loader_read, code_read, io_read,
    input wire io_allowed,
    output wire app_write, code_write,
    input wire [31:0] address, write_data, ram_read, seconds,
    input wire [2:0] memop,
    input wire [1:0] music_status,
    input wire key_ready,
    input wire [15:0] key_data,
    input wire [31:0] key_drops, millis, screen_read, net_read, perf_read, trace_read,
    output wire net_write,
    output wire ram_write, screen_write, first_write, cursor_write, key_pop,
    output wire [31:0] cpu_read,
    output reg [3:0] lanes,
    output reg [31:0] aligned
);
    // RAM and character memory share the RV32I byte lanes.
    always @* begin
        case (memop)
            3'b000: begin lanes = 4'b0001 << address[1:0]; aligned = {4{write_data[7:0]}}; end
            3'b001: begin lanes = address[1] ? 4'b1100 : 4'b0011; aligned = {2{write_data[15:0]}}; end
            3'b010: begin lanes = 4'b1111; aligned = write_data; end
            default: begin lanes = 0; aligned = 0; end
        endcase
    end
    wire ram_select = address[31:16] == 16'h0010;
    wire writing = store && !reset && !running;
    wire app_select=(running || loading) && address[31:15]==(32'h110000>>15);
    wire code_select=loading && address[31:15]==(32'h610000>>15) && !address[1:0];
    assign app_write = store && !reset && app_select;
    assign code_write = writing && memop==2 && code_select;
    wire word_write = writing && memop == 3'b010;
    assign ram_write = writing && ram_select;
    assign screen_write = writing && address[31:15] == (32'h00200000 >> 15);
    assign first_write = word_write && address == 32'h00208000;
    assign cursor_write = word_write && address == 32'h00208004;
    assign key_pop = word_write && address == 32'h00300008;

    // Match the synchronous RAM read latency used by the CPU's MEM stage.
    reg selected_ram, selected_screen, selected_net, selected_loader, selected_code, selected_trace;
    assign net_write=writing && address[31:16]==16'h0050;
    reg [31:0] peripheral_data;
    always @(posedge clk) begin
        selected_ram <= (ram_select && !running) || app_select;
        selected_screen <= !running && address[31:15]==(32'h00200000 >> 15);
        selected_net <= !running && address[31:16]==16'h0050;
        selected_loader <= !running && address[31:16]==16'h0060;
        selected_code <= code_select;
        selected_trace <= !running && address[31:14]==(32'h00800000>>14);
        if (io_allowed) peripheral_data<=io_read;
        else if (running) peripheral_data<=0;
        else case (address)
            32'h00300000: peripheral_data <= {31'b0, key_ready};
            32'h00300004: peripheral_data <= {16'b0, key_data};
            32'h0030000c: peripheral_data <= key_drops;
            32'h00900000: peripheral_data <= {30'b0,music_status};
            32'h00400004: peripheral_data <= millis;
            32'h00400000: peripheral_data <= seconds;
            default: peripheral_data <= address[31:6]==26'h0010004 && address[1:0]==0 ? perf_read : 0;
        endcase
    end
    assign cpu_read = selected_ram ? ram_read : selected_screen ? screen_read :
                      selected_net ? net_read : selected_loader ? loader_read :
                      selected_code ? code_read : selected_trace ? trace_read : peripheral_data;
endmodule
