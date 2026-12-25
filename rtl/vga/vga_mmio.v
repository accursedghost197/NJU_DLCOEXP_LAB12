`timescale 1ns/1ps
module vga_mmio(
`ifdef MYOS_DDR
    input wire [8:0] clip_count,output wire [8:0] clip_slot,
    input wire [12:0] clip_sprite,
    input wire wall_valid,input wire [11:0] wall_rgb,
`endif
    input wire clk, reset, valid, skip, link,
    input wire music_clk, music_active, music_write,
    input wire [11:0] music_addr,
    input wire [15:0] music_data, music_cursor,
    input wire [9:0] x, y,
    input wire screen_write, first_write, cursor_write, theme_write,
    input wire [14:0] address,
    input wire [31:0] write_data, aligned,
    input wire [3:0] lanes,
    output wire [31:0] read_pair,
    output wire [11:0] rgb
);
    // Two 16-bit cells per word; each cell holds an ASCII byte and a style byte.
    // Visible words 0..34 on all rows. term_overlay additionally uses 35..63
    // on even rows below 58, and 35..40 on their odd partners. Pack the
    // upper rows' last three words into free odd-row slots 48..63.
    function [12:0] packed_addr;
        input [12:0] a;
        begin
            if (!a[12]) packed_addr=a;
            else if (!a[5]) packed_addr={2'b10,a[11:6],a[4:0]};
            else packed_addr={2'b00,a[11:8],3'b111,a[7:6],a[1:0]};
        end
    endfunction
    (* ram_style="block" *) reg [31:0] cells [0:4095];
    (* ram_style="block" *) reg [31:0] history [0:2047];
    wire [12:0] cpu_index=packed_addr(address[14:2]);
    reg [31:0] read_lo,read_hi;
    reg hi;
    assign read_pair=hi ? read_hi : read_lo;
    // synthesis translate_off
    function [31:0] inspect_word;
        input [12:0] a;
        reg [12:0] p;
        begin
            p=packed_addr(a);
            inspect_word=p[12]?history[p[10:0]]:cells[p[11:0]];
        end
    endfunction
    // synthesis translate_on
    reg [6:0] first_row;
    reg [15:0] cursor;
    reg show_mascot, paused;
    reg [1:0] theme;
    reg [23:0] blink;
    always @(posedge clk) begin
        if (reset) begin
            first_row <= 0;
            cursor <= 0;
            show_mascot <= 0;
            paused <= 0;
            theme <= 0;
            blink <= 0;
        end else begin
            if (first_write) first_row <= write_data[6:0];
            if (theme_write) theme <= write_data[1:0];
            if (cursor_write) begin
                cursor <= write_data[15:0];
                show_mascot <= write_data[16];
                paused <= write_data[17];
            end
            blink <= blink + 1'b1;
        end
    end
    // CPU uses aligned word loads for scrollback and byte enables for updates.
    always @(posedge clk) begin
        hi<=cpu_index[12];
        read_lo<=cells[cpu_index[11:0]];
        read_hi<=history[cpu_index[10:0]];
    end
    integer i;
    always @(posedge clk)
        for (i=0;i<4;i=i+1) begin
            if (screen_write && lanes[i] && !cpu_index[12])
                cells[cpu_index[11:0]][8*i +: 8] <= aligned[8*i +: 8];
            if (screen_write && lanes[i] && cpu_index[12])
                history[cpu_index[10:0]][8*i +: 8] <= aligned[8*i +: 8];
        end

    // 70 columns of 9x16 glyphs, centred between five-pixel side margins.
    wire inside_cells = valid && x >= 5 && x < 635;
    reg [6:0] col;
    reg [3:0] dot;
    always @(posedge clk) begin
        if (reset || !inside_cells) begin col <= 0; dot <= 0; end
        else if (dot == 8) begin col <= col + 1'b1; dot <= 0; end
        else dot <= dot + 1'b1;
    end
    wire [4:0] line = y[8:4];
    wire [7:0] sum = {1'b0,first_row} + {1'b0,line} - 1'b1;
    wire [6:0] physical = line == 0 ? 7'd127 :
                          sum >= 127 ? sum - 8'd127 : sum;
    wire [12:0] scan_index=packed_addr({physical,col[6:1]});
    reg [31:0] pair_lo,pair_hi;
    reg scan_hi;
    wire [31:0] pair=scan_hi ? pair_hi : pair_lo;
    reg selected_q;
    reg odd, inside_d, inside_q, cursor_d, cursor_q, enabled_d, enabled_q;
    reg [3:0] row_d, dot_d, dot_q;
    reg [4:0] line_d, line_q;
    reg [2:0] style_q;
    reg [3:0] paper_q;
    // Independent character plane, same scan latency as the terminal.
    (* ram_style="block" *) reg [15:0] music_cells [0:4095];
    reg [15:0] music_cell;
    reg music_d;
    always @(posedge music_clk)
        if (music_write) music_cells[music_addr] <= music_data;
    always @(posedge clk) begin
        music_cell <= music_cells[{line,col}];
        music_d <= music_active;
    end
    wire [15:0] selected_cursor = music_active ? music_cursor : cursor;
    wire [6:0] cursor_row = music_active ? {2'b0,line} : physical;
    wire [15:0] cell_data = music_d ? music_cell : odd ? pair[31:16] : pair[15:0];
    wire [8:0] glyph;
    wire splash;
    wire [11:0] splash_addr,splash_rgb;
    boot_splash startup(.clk(clk),.reset(reset),.skip(skip),.link(link),.valid(valid),
        .x(x),.y(y),.glyph(glyph),.active(splash),.font_addr(splash_addr),.rgb(splash_rgb));
    font_rom font(.clk(clk), .addr(splash ? splash_addr : {cell_data[7:0],row_d}), .glyph(glyph));
    always @(posedge clk) begin
        pair_lo <= cells[scan_index[11:0]];
        pair_hi <= history[scan_index[10:0]];
        scan_hi <= scan_index[12];
        odd <= col[0];
        row_d <= y[3:0];
        dot_d <= dot; dot_q <= dot_d;
        line_d <= line; line_q <= line_d;
        inside_d <= inside_cells; inside_q <= inside_d;
        enabled_d <= selected_cursor[15]; enabled_q <= enabled_d;
        selected_q <= cell_data[11];
        style_q <= cell_data[10:8];
        paper_q <= cell_data[15:12];
        cursor_d <= !selected_cursor[14] && !blink[23] && {cursor_row,col} == selected_cursor[13:0] && y[3:0] >= 14;
        cursor_q <= cursor_d;
    end

    localparam BG = 12'h112, HEADER_BG = 12'h245;
    reg [11:0] ink;
    always @* begin
        case (style_q)
            1: ink = 12'h5ec; // prompt
            2: ink = 12'haec; // result
            3: ink = 12'hfa8; // error
            4: ink = 12'heff; // title
            default: ink = 12'hdee;
        endcase
    end
    wire [11:0] bg = theme==1 ? 12'h210 : theme==2 ? 12'h011 : BG;
    wire [11:0] header = theme==1 ? 12'h531 : theme==2 ? 12'h142 : HEADER_BG;
    wire [11:0] accent = theme==1 ? 12'hfb4 : theme==2 ? 12'h4f8 : 12'h5ec;
    wire [11:0] color = !theme || style_q==3 || style_q==4 ? ink :
                        style_q==1 ? accent : theme==1 ? 12'hfd8 : 12'hafa;
    // High nibble zero retains the original terminal styles and selection.
    // Desktop cells use independent four-bit foreground and background.
    function [11:0] palette;
        input [3:0] index;
        begin
            case (index)
                 0: palette=12'h112;
                 1: palette=12'h123;
                 2: palette=12'h246;
                 3: palette=12'h58a;
                 4: palette=12'h5ed;
                 5: palette=12'hfd7;
                 6: palette=12'hf88;
                 7: palette=12'hfff;
                 8: palette=12'h324;
                 9: palette=12'h547;
                10: palette=12'h966;
                11: palette=12'hbac;
                12: palette=12'h376;
                13: palette=12'hcdf;
                14: palette=12'h213;
                15: palette=12'heef;
            endcase
        end
    endfunction
    wire [3:0] desktop_color=glyph[dot_q] ? {selected_q,style_q} : paper_q;
    // Two synchronous lookups match the cell and glyph pipeline. A zero
    // index leaves the landscape visible. Only the launcher sets bit 16.
    (* rom_style="block" *) reg [5:0] mascot[0:16383];
    (* rom_style="block" *) reg [5:0] mascot1[0:16383],mascot2[0:16383];
    (* rom_style="distributed" *) reg [5:0] sprite_map[0:63];
    initial $readmemh("mascot_map.mem",sprite_map);
    initial $readmemh("mascot1.mem",mascot1);
    initial $readmemh("mascot2.mem",mascot2);
    (* rom_style="distributed" *) reg [11:0] fur[0:63];
    initial $readmemh("mascot.mem",mascot);
    initial $readmemh("mascot_palette.mem",fur);
    wire [9:0] sx=x-10'd354, sy=y-10'd192;
    wire home=show_mascot && !music_active;
    wire playing,reaction_opaque;
    wire [11:0] reaction_rgb;
    wire toggle_g=cursor_write && write_data[18] && write_data[16];
    wire legacy_play,legacy_opaque;
    wire [11:0] legacy_rgb;
`ifdef MYOS_DDR
    wire cached=|clip_count;
    reg pending_g,clip_play;
    reg [8:0] clip_frame;
    reg [2:0] scans;
    assign clip_slot=clip_play ? 9'd16+clip_frame : 0;
    always @(posedge clk) begin
        if (reset || !home || !cached) begin
            pending_g<=0; clip_play<=0; clip_frame<=0; scans<=0;
        end else if (valid && x==639 && y==479) begin
            pending_g<=0;
            if (pending_g ^ toggle_g) begin
                clip_play<=!clip_play; clip_frame<=0; scans<=0;
            end else if (clip_play) begin
                if (scans==5) begin
                    scans<=0;
                    if (clip_frame+1'b1>=clip_count) clip_play<=0;
                    else clip_frame<=clip_frame+1'b1;
                end else scans<=scans+1'b1;
            end
        end else if (toggle_g) pending_g<=!pending_g;
    end
    assign playing=clip_play || legacy_play;
    assign reaction_opaque=clip_play ? clip_sprite[12] : legacy_opaque;
    assign reaction_rgb=clip_play ? clip_sprite[11:0] : legacy_rgb;
`else
    wire cached=0;
    assign playing=legacy_play;
    assign reaction_opaque=legacy_opaque;
    assign reaction_rgb=legacy_rgb;
`endif
    desktop_reaction reaction(.clk(clk),.reset(reset),.valid(valid),.home(home),
        .toggle(toggle_g && !cached),
        .x(x),.y(y),.playing(legacy_play),.opaque(legacy_opaque),.rgb(legacy_rgb));
    // One source sample per VGA pixel. Empty tiles share a transparent bank entry.
    wire [5:0] tile_id=sprite_map[{sy[7:5],sx[7:5]}];
    wire [13:0] tile_addr={tile_id[3:0],sy[4:0],sx[4:0]};
    reg [1:0] sprite_bank;
    reg [5:0] index0,index1,index2;
    wire [5:0] index_d=sprite_bank==0 ? index0 : sprite_bank==1 ? index1 : index2;
    reg in_sprite_d, opaque_q;
    reg [11:0] sprite_q;
    always @(posedge clk) begin
        in_sprite_d <= valid && home && !playing && sx<256 && sy<256;
        sprite_bank<=tile_id[5:4];
        index0<=mascot[tile_addr];
        index1<=mascot1[tile_addr];
        index2<=mascot2[tile_addr];
        opaque_q <= in_sprite_d && index_d!=0;
        sprite_q <= fur[index_d];
    end
    // Only desktop blanks use the sky. Text, opaque sprites and Audio win.
    wire [11:0] dusk_rgb;
    dusk wallpaper(.clk(clk),.reset(reset),.valid(valid),.active(home),
                   .paused(paused),.x(x),.y(y),.rgb(dusk_rgb));
    reg home_d,home_q,wall_q,shadow_q;
    always @(posedge clk) begin
        home_d<=home;
        home_q<=home_d;
        wall_q<=cell_data==16'hff20;
        shadow_q<=cell_data==16'hee20;
    end
`ifdef MYOS_DDR
    // Card corners and top rim are resolved at VGA pixel pitch.
    wire [9:0] cx=x>=275 ? x-275 : x>=158 ? x-158 : x-32;
    wire [9:0] cy=y>=304 ? y-304 : y>=192 ? y-192 : y-80;
    wire [9:0] edge_x=cx<54 ? cx : 107-cx;
    wire [9:0] edge_y=cy<48 ? cy : 95-cy;
    reg bevel_d,bevel_q,rim_d,rim_q,card_d,card_q;
    always @(posedge clk) begin
        card_d<=cx<108 && cy<96 && (x<275 || y<304);
        card_q<=card_d;
        bevel_d<=edge_x<7 && edge_y<7 && edge_x[3:0]+edge_y[3:0]<6;
        bevel_q<=bevel_d;
        rim_d<=cy==0; rim_q<=rim_d;
    end
    wire [11:0] landscape=wall_valid ? wall_rgb : dusk_rgb;
    wire [11:0] glass=12'h123+{3'b0,landscape[11],3'b0,landscape[7],3'b0,landscape[3]};
`else
    wire [11:0] landscape=dusk_rgb;
`endif
    assign rgb = splash ? splash_rgb : !enabled_q ? bg :
                 reaction_opaque ? reaction_rgb : opaque_q ? sprite_q :
                 `ifdef MYOS_DDR
                 home_q && card_q && bevel_q ? landscape :
                 home_q && card_q && rim_q ? (paper_q==4 ? 12'hcfe : 12'h99c) :
                 home_q && card_q && paper_q==1 && desktop_color==1 ? glass :
`endif
                 home_q && inside_q && wall_q ? landscape :
                 home_q && inside_q && shadow_q ?
                    {1'b0,landscape[11:9],1'b0,landscape[7:5],1'b0,landscape[3:1]} :
                 inside_q && |paper_q ? palette(desktop_color) :
                 inside_q && cursor_q ? accent :
                 inside_q && (glyph[dot_q] ^ selected_q) ? color : line_q==0 ? header : bg;
endmodule
