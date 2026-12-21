`timescale 1ns/1ps
module lab12_memory(
    input wire clk,
    input wire [31:0] pc, address, aligned,
    input wire [3:0] lanes,
    input wire [2:0] memop,
    input wire ram_write, running, app_write, code_write,
    input wire [15:0] text_bytes,
    output wire [31:0] instruction, code_read,
    output wire invalid_fetch,
    output reg fetch_error,
    output reg [31:0] ram_read
);
    (* rom_style = "block" *) reg [31:0] rom [0:16383];
    (* ram_style = "block" *) reg [31:0] ram [0:16383];
    initial $readmemh("program.mem", rom);
    initial $readmemh("data.mem", ram);

    (* ram_style = "block" *) reg [31:0] app_code[0:8191], app_data[0:8191];
    reg [31:0] rom_q, code_q, readback_q, app_q, ram_q;
    reg fetch_app, select_app;
    assign instruction=fetch_error ? 0 : fetch_app ? code_q:rom_q;
    assign code_read=readback_q;
    wire [31:0] word=select_app ? app_q:ram_q;
    reg [1:0] offset;
    reg [2:0] read_op;
    // The trace samples IF on this edge, before fetch_error is registered.
    assign invalid_fetch=pc[1:0]!=0 || (running ?
        (pc[31:16]!=16'h0001 || pc[15:0]>=text_bytes) : |pc[31:16]);
    integer i;
    always @(posedge clk) begin
        fetch_app<=running;
        fetch_error<=invalid_fetch;
        rom_q<=rom[pc[15:2]];
        code_q<=app_code[pc[14:2]];
        if (code_write) app_code[address[14:2]]<=aligned;
        readback_q<=app_code[address[14:2]];
        select_app<=address[31:15]==(32'h110000>>15);
        ram_q<=ram[address[15:2]];
        app_q<=app_data[address[14:2]];
        for (i=0;i<4;i=i+1)
            if (app_write && lanes[i]) app_data[address[14:2]][i*8 +: 8]<=aligned[i*8 +: 8];
        for (i = 0; i < 4; i = i + 1)
            if (ram_write && lanes[i]) ram[address[15:2]][i*8 +: 8] <= aligned[i*8 +: 8];
        offset <= address[1:0];
        read_op <= memop;
    end
    wire [31:0] shifted = word >> {offset, 3'b000};
    always @* begin
        case (read_op)
            3'b000: ram_read = {{24{shifted[7]}}, shifted[7:0]};
            3'b001: ram_read = {{16{shifted[15]}}, shifted[15:0]};
            3'b100: ram_read = {24'b0, shifted[7:0]};
            3'b101: ram_read = {16'b0, shifted[15:0]};
            default: ram_read = word;
        endcase
    end
endmodule
