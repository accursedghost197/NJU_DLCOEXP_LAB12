`timescale 1ns/1ps
// Standalone bus test. The board program and the loader share one decoder.
module io_permissions_test;
    reg clk=0,reset=1,load=0,store=0;
    always #20 clk=~clk;
    reg [31:0] addr=0,data=0;
    reg [2:0] op=2;
    wire allowed,running,cpu_reset;
    wire [15:0] leds;
    wire [31:0] read_data;
    localparam CTRL=32'h00600000, IO=32'h00700000;
    board_io #(.MS(5)) panel(.player(1'b0),.elapsed(16'd0),.clk(clk),.reset(reset),.load(load),.store(store),
        .memop(op),.address(addr),.wdata(data),.millis(32'd1234),
        .switches(16'h5a50),.buttons(5'd0),.allowed(allowed),.rdata(read_data),
        .leds(leds),.an(),.seg(),.dp());
    app_loader #(.WATCHDOG(500)) loader(.clk(clk),.reset(reset),.auto_switch(1'b0),
        .store(store),.load(load),.fetch_fault(1'b0),.io_allowed(allowed),
        .address(addr),.write_data(data),.memop(op),.running(running),
        .loading(),.text_bytes(),.cpu_reset(cpu_reset),.boot_pc(),.read_data());

    task write_word;
        input [31:0] a,d;
        begin
            addr=a; data=d; store=1; op=2;
            @(negedge clk); store=0;
        end
    endtask
    task start_app;
        begin
            repeat(4) @(negedge clk);
            write_word(CTRL,1); write_word(CTRL+16,4);
            write_word(CTRL,2); write_word(CTRL,3);
            repeat(4) @(negedge clk);
            if (running!==1 || cpu_reset!==0) $fatal(1,"app launch");
        end
    endtask
    task reject;
        input [31:0] a;
        input [2:0] size;
        input wr;
        begin
            start_app;
            addr=a; op=size; data=0; store=wr; load=!wr;
            #1;
            if (allowed!==0) $fatal(1,"permission granted %h",a);
            @(negedge clk); store=0; load=0;
            if (running!==0 || loader.reason!==4 || leds!==16'hbeef)
                $fatal(1,"no protection or changed LED %h",a);
        end
    endtask
    integer i;
    initial begin
        repeat (3) @(negedge clk); reset=0;
        start_app;
        write_word(IO+8,32'h1234beef);
        write_word(IO+12,32'hcafefeed);
        write_word(IO+16,32'h5555);
        write_word(IO+20,31);
        load=1;
        for (i=0;i<7;i=i+1) begin
            addr=IO+i*4;
            @(negedge clk);
            if (allowed!==1 || running!==1) $fatal(1,"rejected valid port %d",i);
            case(i)
                0: if (read_data!==32'h5a50) $fatal(1,"switches");
                1,5: if (read_data!==0) $fatal(1,"buttons");
                2: if (read_data!==32'hbeef) $fatal(1,"leds");
                3: if (read_data!==32'hcafefeed) $fatal(1,"digits");
                4: if (read_data!==32'h5555) $fatal(1,"mask");
                6: if (read_data!==1234) $fatal(1,"timer");
            endcase
        end
        load=0; write_word(CTRL+8,0);
        if (running!==0 || loader.reason!==1) $fatal(1,"normal exit");
        reject(IO,2,1); reject(IO+4,2,1); reject(IO+24,2,1);
        reject(IO+8,0,1); reject(IO+8,1,1); reject(IO+9,2,1);
        reject(IO+8,1,0); reject(IO+28,2,0); reject(IO+32,2,1);
        reject(32'h00500000,2,0); reject(32'h00208008,2,1);
        reject(32'h00400100,2,1); reject(32'h00100000,2,1);
        reject(32'h00900000,2,0); reject(32'h00900000,2,1); reject(32'h00900004,2,1);
        $display("PASS M10 seven readable ports, four writable ports, 16 denied accesses");
        $finish;
    end
    initial #50000 $fatal(1,"permissions timeout");
endmodule
