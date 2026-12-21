`timescale 1ns/1ps
// Independent of the soft reset on app entry and exit. A terminal
// command can also bracket a short offline example in resident ROM.
module pipeline_trace(
    input wire clk,reset,cpu_reset,running,write,
    input wire [255:0] sample,
    input wire [31:0] address,wdata,
    output wire [31:0] read_data
);
    localparam CTRL=32'h00800000;
    reg prev_running, manual, app, first_mode, next_first;
    reg [8:0] count;
    reg [7:0] head;
    reg [31:0] cycles;
    wire start_app=running && !prev_running;
    wire command=write && !running && !cpu_reset && address==CTRL;
    wire capture=(manual || running) && !cpu_reset && !reset && !start_app &&
                 !(first_mode && count[8]);
    (* ram_style="block" *) reg [255:0] samples[0:255];
    reg [255:0] row;
    reg [31:0] status;
    reg [2:0] field;
    reg window;
    wire [7:0] oldest=count[8] ? head:8'd0;
    always @(posedge clk) begin
        if (capture) samples[head]<=sample;
        row<=samples[address[12:5]];
        field<=address[4:2];
        window<=address[13] && !(|address[1:0]);
        case (address)
            CTRL: status<={12'b0,next_first,first_mode,app,oldest,count};
            CTRL+4: status<=cycles;
            default: status<=0;
        endcase
        prev_running<=running;
        if (reset) begin
            prev_running<=0; manual<=0; app<=0; first_mode<=0; next_first<=0;
            count<=0; head<=0; cycles<=0;
        end else if (start_app || (command && (wdata==1 || wdata==0))) begin
            manual<=!start_app && wdata==1;
            app<=start_app;
            first_mode<=start_app && next_first;
            count<=0; head<=0; cycles<=0;
        end else begin
            if (command && wdata==2) manual<=0;
            if (command && (wdata==3 || wdata==4)) next_first<=wdata==3;
            if (capture) begin
                head<=head+1'b1;
                if (!count[8]) count<=count+1'b1;
                cycles<=cycles+1'b1;
            end
        end
    end
    assign read_data=window ? row[field*32+:32] : status;
endmodule
