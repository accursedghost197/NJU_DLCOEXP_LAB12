`timescale 1ns/1ps
// Post-mix visualizer. Both clocks are related. A token changes once per
// published PCM sample. No ready/backpressure path to the sound generator.
module music_scope(
    input wire clk,reset,player,wave,token,
    input wire [7:0] pcm,
    input wire [9:0] x,y,
    output reg cover, output reg [11:0] color, output wire [15:0] meter
);
    reg seen;
    wire take=token!=seen;
    wire [7:0] magnitude=pcm>=128 ? pcm-128 : 128-pcm;
    wire [5:0] level=magnitude>=63 ? 63 : magnitude[5:0];
    reg [5:0] peak,hold;
    wire [5:0] maximum=peak>level ? peak : level;
    reg [7:0] count;
    reg [5:0] head;
    reg [7:0] tail;
    reg [5:0] filled;
    reg [7:0] samples;
    (* ram_style="distributed" *) reg [5:0] bars[0:63];
    (* ram_style="distributed" *) reg [7:0] trace_pcm[0:255];
    always @(posedge clk) begin
        seen<=token;
        if (reset || !player) begin
            count<=0; head<=0; tail<=0; peak<=0; hold<=0; filled<=0; samples<=0;
        end else if (take) begin
            count<=count+1'b1;
            if (&count[2:0]) begin
                trace_pcm[tail]<=pcm;
                tail<=tail+1'b1;
                if (samples<128) samples<=samples+1'b1;
            end
            if (&count) begin
                bars[head]<=maximum;
                head<=head+1'b1;
                if (filled<32) filled<=filled+1'b1;
                peak<=0;
                hold<=maximum>=hold ? maximum : hold>2 ? hold-2 : 0;
            end else peak<=maximum;
        end
    end
    genvar n;
    generate for(n=0;n<16;n=n+1) begin: leds
        assign meter[n]=hold>4*n;
    end endgenerate

    // Snapshot the ring pointers above the plot. Extra capacity keeps all
    // selected samples stable while the raster crosses the 112-line window.
    reg [5:0] start,available;
    reg [7:0] base,points;
    reg scope;
    wire [9:0] u=x-64;
    wire [5:0] bar_index=31-u[8:4];
    wire [7:0] sample_index=127-u[8:2];
    wire [7:0] data=trace_pcm[base-1'b1-sample_index];
    wire [7:0] limit=data<76 ? 76 : data>180 ? 180 : data;
    reg [7:0] sample_y,previous;
    reg [5:0] height;
    reg [9:0] line;
    reg [8:0] column;
    reg inside_d,scope_d;
    wire [7:0] above=sample_y<previous ? sample_y : previous;
    wire [7:0] below=sample_y>previous ? sample_y : previous;
    wire [9:0] bottom=219-line;
    wire [7:0] size=height>51 ? 102 : {height,1'b0};
    always @(posedge clk) begin
        if (reset || !player) begin
            start<=0; available<=0; base<=0; points<=0; scope<=0;
        end else if (x==0 && y==110) begin
            start<=head; available<=filled; base<=tail; points<=samples; scope<=wave;
        end
        line<=y; column<=u[8:0]; scope_d<=scope;
        inside_d<=player && u<512 && y>=112 && y<224;
        height<=bar_index<available ? bars[start-1'b1-bar_index] : 0;
        sample_y<=sample_index<points ? 9'd296-limit : 8'd168;
        previous<=sample_y;
        cover<=inside_d;
        if (scope_d)
            // Do not join the left edge to the newest point on the right.
            color<=(column==0 ? (line+1>=sample_y && line<=sample_y+1) :
                                 (line+1>=above && line<=below+1)) ? 12'h6fe :
                   line==168 ? 12'h487 : (column[5:0]==0 || line[4:0]==8) ? 12'h235 : 12'h123;
        else
            color<=column[3:0]<2 || column[3:0]>13 ? 12'h123 :
                   bottom<=size && bottom+2>=size ? 12'hffe :
                   bottom<=size && bottom[2:0]<6 ? (bottom>75 ? 12'hf98 : bottom>47 ? 12'hfd7 : 12'h5ed) :
                   bottom[2:0]<6 ? 12'h235 : 12'h123;
    end
endmodule
