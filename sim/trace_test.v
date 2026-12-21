`timescale 1ns / 1ps
module trace_test;
    reg clk=0,reset=1,cpu_reset=0,running=0,write=0;
    reg [31:0] address=0,data=0,n=0;
    wire [31:0] result;
    always #5 clk=~clk;
    pipeline_trace dut(clk,reset,cpu_reset,running,write,{8{n}},address,data,result);
    task command;
        input [31:0] value;
        begin
            address='h800000; data=value; write=1;
            @(negedge clk); write=0;
        end
    endtask
    task check;
        input [31:0] addr,expected;
        begin
            address=addr;
            @(negedge clk);
            if (result!==expected) $fatal(1,"%h got %h want %h",addr,result,expected);
        end
    endtask
    task app;
        begin
            running=1; cpu_reset=1; repeat(3) @(negedge clk);
            cpu_reset=0;
            for(n=0;n<600;n=n+1) @(negedge clk);
            cpu_reset=1; running=0; repeat(3) @(negedge clk);
            cpu_reset=0;
        end
    endtask
    initial begin
        repeat (2) @(negedge clk); reset=0;
        app;
        check('h800004,600);
        check('h800000,(1<<17)+(88<<9)+256);
        check('h802000+88*32,344);
        check('h802000+87*32+28,599);
        command(3);
        app;
        check('h800004,256);
        check('h800000,(7<<17)+256);
        check('h802000,0);
        check('h803ffc,255);
        command(0);
        check('h800000,1<<19);
        reset=1; @(negedge clk); reset=0;
        check('h800000,0);
        $display("PASS M12 first, last, two wraps, CPU restart, clear and board reset");
        $finish;
    end
endmodule
