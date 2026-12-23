`timescale 1ns/1ps
// Only the resident ROM may arm an image. Application exit resets the CPU,
// not the PHY, video timing, saved reason or captured output.
module app_loader #(parameter integer WATCHDOG=125000000)(
    input wire clk, reset, auto_switch, store, load, fetch_fault, io_allowed,
    input wire [31:0] address, write_data,
    input wire [2:0] memop,
    output reg running, loading,
    output reg [15:0] text_bytes,
    output wire cpu_reset, first_fetch, output wire [31:0] boot_pc,
    output wire [31:0] read_data
);
    localparam BASE=32'h00600000;
    reg valid, automatic_boot;
    // Thermometer sequence 111 -> 011 -> 001 -> 000. Drive the CPU
    // asynchronous reset from a single flip-flop, never a counter decode.
    reg [2:0] restart=3'b111;
    reg [3:0] reason;
    reg [31:0] exit_code;
    reg [$clog2(WATCHDOG+1)-1:0] ticks;
    reg [10:0] count;
    reg overflow;
    (* ram_style="block" *) reg [7:0] output_ram[0:1023];
    reg [7:0] captured;
    reg reading_output;
    reg [31:0] control;
    assign cpu_reset=restart[0];
    // The final restart edge reads the entry instruction from synchronous
    // BRAM. The CPU consumes it on the immediately following falling edge.
    assign first_fetch=running && restart==1 && !reset;
    assign boot_pc=running ? 32'h10000 : 0;
    wire word_write=store && memop==2;
    wire put_char=running && word_write && address==BASE+4;
    wire exit_app=running && word_write && address==BASE+8;
    wire in_data=address[31:15]==(32'h110000>>15);
    wire unaligned=(memop[1:0]==2 && |address[1:0]) ||
                   (memop[1:0]==1 && address[0]);
    wire violation=(load || store) && !(in_data && !unaligned) && !put_char && !exit_app && !io_allowed;
    assign read_data=reading_output ? {24'd0,captured}:control;
    wire launch=word_write && address==BASE && write_data==3 && valid && !loading;
    wire retire=exit_app || ticks==WATCHDOG-1 || fetch_fault || violation;
    always @(posedge clk) begin
        if (reset) restart<=3'b111;
        else if (cpu_reset) restart<={1'b0,restart[2:1]};
        else if (running ? retire : (fetch_fault || launch)) restart<=3'b111;
    end

    always @(posedge clk) begin
        if (put_char && !count[10]) output_ram[count[9:0]]<=write_data[7:0];
        captured<=output_ram[address[11:2]];
        reading_output<=address[15:12]==1;
        case (address)
            BASE: control<={24'd0,reason,automatic_boot,running,valid,loading};
            BASE+8: control<=exit_code;
            BASE+12: control<={overflow,20'd0,count};
            BASE+16: control<={16'd0,text_bytes};
            default: control<=0;
        endcase
        if (reset) begin
            running<=0; loading<=0; valid<=0;
            text_bytes<=0; reason<=0; exit_code<=0;
            automatic_boot<=auto_switch;
            ticks<=0; count<=0; overflow<=0;
        end else if (cpu_reset) begin
            // Hold the loader state until the synchronous instruction fetch.
        end
        else if (running) begin
            ticks<=ticks+1'b1;
            if (put_char) begin
                if (!count[10]) count<=count+1'b1;
                else overflow<=1;
            end
            if (retire) begin
                exit_code<=exit_app ? write_data:0;
                reason<=exit_app ? 1 : violation ? 4 : fetch_fault ? 3 : 2;
                running<=0;
            end
        end else if (fetch_fault) begin
            valid<=0; loading<=0; automatic_boot<=0;
            reason<=3;
        end else if (word_write) begin
            if (address==BASE+16 && loading)
                text_bytes<=(write_data<=32768 && write_data[1:0]==0) ? write_data[15:0]:0;
            if (address==BASE) begin
                case (write_data)
                    0,1: begin
                        loading<=write_data[0]; valid<=0; reason<=0;
                        text_bytes<=0; automatic_boot<=0;
                    end
                    2: if (loading && text_bytes!=0) begin loading<=0; valid<=1; end
                    3: if (valid && !loading) begin
                        valid<=0; running<=1;
                        ticks<=0; reason<=0; count<=0; overflow<=0; exit_code<=0;
                    end
                    default: ;
                endcase
            end
        end
    end
endmodule
