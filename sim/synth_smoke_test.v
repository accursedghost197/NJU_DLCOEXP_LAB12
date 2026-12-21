`timescale 1ns/1ps
// Observe the integrated core in steady state after the synth UI redraw.
module synth_smoke_test(input wire clk, write, pwm, sd, input wire [7:0] sample);
    task check_stream;
        integer cycles, changes, edges, samples, last, peak;
        reg [7:0] previous;
        reg prev_pwm;
        begin
            cycles=0; changes=0; edges=0; samples=0; last=0; peak=0;
            prev_pwm=pwm; previous=128;
            while (samples<128 && cycles<320000) begin
                @(posedge clk);
                cycles=cycles+1;
                if (sd!==1) $fatal(1,"amplifier disabled");
                if (pwm!=prev_pwm) edges=edges+1;
                prev_pwm=pwm;
                if (write) begin
                    if (samples && cycles-last>peak) peak=cycles-last;
                    last=cycles;
                    if (previous!=sample) changes=changes+1;
                    previous=sample;
                    samples=samples+1;
                end
            end
            $display("synth: %0d samples, %0d cycles, peak gap %0d, %0d PWM edges",samples,cycles,peak,edges);
            if (samples!=128 || cycles<285000 || cycles>296000 || peak>4536 ||
                edges<1000 || changes==0) $fatal(1,"synth rate or output");
        end
    endtask
endmodule
