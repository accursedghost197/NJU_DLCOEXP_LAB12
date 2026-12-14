`timescale 1ns/1ps
// Simulated LAN8720A and a single direct host. Drive the pins only.
// Build checksums independently of the firmware and check the MAC's FCS.
module rmii_peer(
    input wire clk, rst_n, mdc, input wire txen, input wire [1:0] txd,
    inout wire mdio, output reg crs=0, output reg [1:0] rxd=0
);
    reg online=0, supported=1;
    integer bit_no=0;
    reg [13:0] command;
    reg [15:0] value;
    assign mdio=bit_no==47 ? 1'b0 : bit_no>=48 ? value[63-bit_no] : 1'bz;
    always @(negedge mdc or negedge rst_n) begin
        if (!rst_n) bit_no<=0;
        else bit_no<=(bit_no+1)%64;
    end
    always @(posedge mdc) begin
        if (rst_n) begin
            if (bit_no<32 && mdio!==1) $fatal(1,"MDIO preamble");
            if (bit_no>=32 && bit_no<46) command<={command[12:0],mdio};
            if (bit_no==46) begin
                if (command[13:5]!==9'b011000001) $fatal(1,"PHY read command %b",command);
                case (command[4:0])
                    1: value<=online ? 16'h24:0;
                    31: value<=supported ? 16'h1018:16'h1014;
                    default: $fatal(1,"unexpected register");
                endcase
            end
        end
    end

    reg [7:0] frame[0:1517];
    integer n;
    function [31:0] crc;
        input integer size;
        integer j,k;
        reg [31:0] c;
        begin
            c='hffffffff;
            for (j=0;j<size;j=j+1) begin
                c=c^frame[j];
                for (k=0;k<8;k=k+1) c=(c>>1)^(c[0] ? 32'hedb88320:0);
            end
            crc=~c;
        end
    endfunction
    function [15:0] check;
        input integer a,limit,sum;
        integer j;
        begin
            for (j=a;j<limit;j=j+2)
                sum=sum+{frame[j],(j+1<limit ? frame[j+1]:8'd0)};
            while (sum>65535) sum=(sum&65535)+(sum>>16);
            check=~sum;
        end
    endfunction
    task capture;
        integer i;
        reg [31:0] actual;
        begin
            @(posedge txen);
            for (i=0;i<32;i=i+1) begin
                @(negedge clk);
                if (txd!==(i==31 ? 2'd3:2'd1)) $fatal(1,"preamble/SFD");
            end
            @(negedge clk);
            n=0;
            while (txen) begin
                for(i=0;i<4;i=i+1) begin
                    frame[n][2*i+:2]=txd;
                    @(negedge clk);
                end
                n=n+1;
            end
            n=n-4;
            actual={frame[n+3],frame[n+2],frame[n+1],frame[n]};
            if (n<60 || actual!==crc(n)) $fatal(1,"bad TX FCS or padding %d",n);
        end
    endtask
    task inject;
        input damage;
        integer i,j;
        reg [31:0] fcs;
        begin
            fcs=crc(n)^damage;
            for(i=0;i<4;i=i+1) frame[n+i]=fcs>>(8*i);
            repeat(64) @(negedge clk);
            crs=1;
            for(i=0;i<32;i=i+1) begin
                rxd=i==31 ? 3:1;
                @(negedge clk);
            end
            for(i=0;i<n+4;i=i+1) for(j=0;j<4;j=j+1) begin
                rxd=frame[i]>>(2*j);
                @(negedge clk);
            end
            crs=0; rxd=0;
        end
    endtask
    task eth;
        integer j;
        begin
            for(j=0;j<6;j=j+1) frame[j]=frame[6+j];
            {frame[6],frame[7],frame[8],frame[9],frame[10],frame[11]}=48'h020000000001;
        end
    endtask
    task arp_reply;
        integer j;
        begin
            capture;
            if (n!=60 || frame[13]!=6 || frame[21]!=1 || frame[31]!=2 || frame[41]!=1)
                $fatal(1,"bad ARP request");
            for(j=42;j<60;j=j+1) if(frame[j]!==0) $fatal(1,"ARP padding");
            eth;
            for(j=0;j<6;j=j+1) begin frame[32+j]=frame[j]; frame[22+j]=frame[6+j]; end
            frame[21]=2; frame[31]=1; frame[41]=2;
            inject(1);
            inject(0);
        end
    endtask
    task media;
        input corrupt;
        integer pseudo;
        reg [15:0] cs;
        begin
            pseudo='hc0a8+'h4d01+'hc0a8+'h4d02+17+n-34;
            {frame[34],frame[35]}=4013;
            {frame[36],frame[37]}=4013;
            frame[40]=0; frame[41]=0;
            cs=check(34,n,pseudo);
            {frame[40],frame[41]}=cs^corrupt;
            inject(0);
        end
    endtask
    reg [7:0] app_image[0:5119];
    initial $readmemh("boot_images.mem",app_image);
    integer app_source;
    reg corrupt_image;
    function [31:0] field;
        input integer at;
        begin field={app_image[at],app_image[at+1],app_image[at+2],app_image[at+3]}; end
    endfunction
    // Re-encode both lengths and checksums when replying with a different
    // payload. The peer checks the board request before changing any bytes.
    task file_rpc;
        input [7:0] kind;
        input integer expected_size, response_size;
        input [8*64-1:0] expected_body, response_body;
        integer pseudo, j;
        reg [15:0] cs;
        begin
            capture;
            pseudo='hc0a8+'h4d01+'hc0a8+'h4d02+17+n-34;
            if (check(14,34,0)!==0 || check(34,n,pseudo)!==0 ||
                n!==66+expected_size || frame[47]!==kind || frame[53]!==42 ||
                frame[49]!==1 || frame[63]!==expected_size)
                $fatal(1,"bad file RPC header type %d, got %d len %d",kind,frame[47],n);
            for (j=0;j<expected_size;j=j+1)
                if (frame[66+j]!==expected_body[8*(expected_size-1-j)+:8])
                    $fatal(1,"bad body type %d byte %d got %h",kind,j,frame[66+j]);
            eth;
            n=66+response_size;
            frame[29]=1; frame[33]=2; frame[49]=2;
            {frame[16],frame[17]}=n-14;
            {frame[38],frame[39]}=n-34;
            {frame[62],frame[63]}=response_size;
            for (j=0;j<response_size;j=j+1)
                if (kind==67 && j>=12)
                    frame[66+j]=app_image[app_source+j-12]^(corrupt_image && j==12);
                else if (kind==67) frame[66+j]=expected_body[8*(11-j)+:8];
                else frame[66+j]=response_body[8*(response_size-1-j)+:8];
            frame[24]=0; frame[25]=0; frame[40]=0; frame[41]=0;
            cs=check(14,34,0);
            {frame[24],frame[25]}=cs;
            pseudo='hc0a8+'h4d01+'hc0a8+'h4d02+17+n-34;
            cs=check(34,n,pseudo);
            {frame[40],frame[41]}=cs;
            inject(0);
        end
    endtask
    task app_manifest;
        input integer slot, kind;
        input [8*8-1:0] expected;
        input integer length;
        reg [351:0] header;
        integer j;
        begin
            for(j=0;j<44;j=j+1) header[8*(43-j)+:8]=app_image[slot*1024+j];
            file_rpc(kind,length,44,expected,header);
        end
    endtask
    task app_parts;
        input integer slot;
        input damage;
        integer base, words;
        begin
            base=slot*1024;
            app_source=base+44;
            corrupt_image=damage;
            words=field(base+16);
            file_rpc(67,12,12+words,{field(base+8),32'd0,32'd0},0);
            if (!damage) begin
                app_source=app_source+words;
                file_rpc(67,12,12+field(base+20),{field(base+8),32'd1,32'd0},0);
            end
        end
    endtask
    // Start with the addresses from the most recent control reply.
    // Vary every pixel, including the byte at each packet boundary.
    task pixels;
        input [31:0] id;
        input [15:0] part;
        input [7:0] seed;
        integer j, pseudo;
        reg [15:0] cs;
        begin
            repeat (2700) @(negedge clk);
            n=1266;
            {frame[16],frame[17]}=1252;
            {frame[34],frame[35]}=4013;
            {frame[36],frame[37]}=4013;
            {frame[38],frame[39]}=1232;
            frame[47]=40;
            {frame[54],frame[55],frame[56],frame[57]}=id;
            {frame[58],frame[59]}=part;
            {frame[60],frame[61]}=16;
            {frame[62],frame[63]}=1200;
            for(j=0;j<1200;j=j+1) frame[j+66]=(part*1200+j)^seed;
            frame[24]=0; frame[25]=0; frame[40]=0; frame[41]=0;
            cs=check(14,34,0);
            {frame[24],frame[25]}=cs;
            pseudo='hc0a8+'h4d01+'hc0a8+'h4d02+17+1232;
            cs=check(34,n,pseudo);
            {frame[40],frame[41]}=cs ? cs:16'hffff;
            inject(0);
        end
    endtask
    task answer;
        input [7:0] kind;
        integer pseudo;
        reg [15:0] cs;
        begin
            capture;
            pseudo='hc0a8+'h4d01+'hc0a8+'h4d02+17+n-34;
            if (check(14,34,0)!==0 || check(34,n,pseudo)!==0 ||
                {frame[36],frame[37]}!=4012 || frame[47]!=kind ||
                {frame[42],frame[43],frame[44],frame[45]}!=="L12N" ||
                frame[49]!=1 || frame[63]!=n-66) $fatal(1,"invalid UDP request %d",kind);
            if (kind==2) repeat (14000) @(negedge clk);
            eth;
            frame[29]=1; frame[33]=2; frame[49]=2;
            if (kind!=1 && frame[53]!=42) $fatal(1,"bad session");
            frame[53]=42;
            frame[40]=0; frame[41]=0;
            cs=check(34,n,pseudo);
            {frame[40],frame[41]}=cs;
            inject(0);
        end
    endtask
endmodule
