#include "desktop.h"
#include "music.h"
#include "desktop_art.h"
#include "mmio.h"
#include "terminal.h"
#include "net.h"
#include "fs.h"
#include "ask.h"
#include "devices.h"
#include "media.h"
#include "trace.h"
#include "perf.h"

enum { HOME_SCREEN=1, FILES, GARDEN, TITLE_ROW=127, PAGE=14, MAX_NAME=60 };
enum { MKDIR=20, COPY=27, MOVE, REMOVE, DELETE_FILE, DIRECTORY=72 };
enum { NEW_FILE=1, NEW_FOLDER, RENAME, PASTE, CONFIRM };
enum { TEXT, FOLDER, IMAGE, VIDEO, SOURCE };
enum { NIGHT=1, BLUE, STEEL, MINT, GOLD, CORAL, WHITE, PLUM,
       PURPLE, ROSE, LILAC, GREEN, ICE, SHADOW, SNOW };

static unsigned still;
static unsigned screen, app, child, direct, last_time, last_session;
static unsigned last_on_page, pasted;
static unsigned start, selected, total, count, target, waiting, dialog, used, cut;
static unsigned header[35];
static char dir[256], path[256], clip[256], input[MAX_NAME+1];
static char names[PAGE][MAX_NAME+1];
static unsigned types[PAGE];
static unsigned char ticket[4];

static unsigned len(const char *s) {
    unsigned n=0;
    while (s[n]) ++n;
    return n;
}
static void copy(char *d,const char *s) { while ((*d++=*s++)) {} }
static int suffix(const char *s,const char *ext) {
    unsigned n=len(s), m=len(ext);
    if (n<m) return 0;
    s+=n-m;
    while (*ext) if ((*s++|32)!=*ext++) return 0;
    return 1;
}
static unsigned kind(const char *s) {
    if (suffix(s,".png") || suffix(s,".bmp") || suffix(s,".jpg") || suffix(s,".jpeg")) return IMAGE;
    if (suffix(s,".gif") || suffix(s,".mp4") || suffix(s,".mov") || suffix(s,".m4v")) return VIDEO;
    if (suffix(s,".cpp") || suffix(s,".h") || suffix(s,".c")) return SOURCE;
    return TEXT;
}
static inline void cell(unsigned x,unsigned y,unsigned ch,unsigned fg,unsigned bg) {
    TEXT_CELLS[(y<<7)+x]=(bg<<12)|(fg<<8)|ch;
}
static void label(unsigned x,unsigned y,const char *s,unsigned fg,unsigned bg) {
    while (*s && x<70) cell(x++,y,(unsigned char)*s++,fg,bg);
}
static void fill(unsigned x,unsigned y,unsigned w,unsigned h,unsigned bg) {
    unsigned c=(bg<<12)|(bg<<8)|' ';
    for (unsigned j=y;j<y+h;++j) {
        unsigned i=x;
        if ((i&1) && w) TEXT_CELLS[(j<<7)+i++]=c;
        for (;i+1<x+w;i+=2) TEXT_WORDS[(j<<6)+(i>>1)]=c|(c<<16);
        if (i<x+w) TEXT_CELLS[(j<<7)+i]=c;
    }
}
static void number(unsigned right,unsigned y,unsigned value,unsigned bg) {
    do {
        cell(right--,y,'0'+value%10,WHITE,bg);
        value/=10;
    } while (value);
}
static void clock_bar(void) {
    last_time=TIMER_SECONDS; last_session=net_session();
    label(47,TITLE_ROW,last_session?"* ONLINE ":"o OFFLINE",last_session?MINT:GOLD,NIGHT);
    unsigned n=last_time;
    for (unsigned i=0;i<3;++i) {
        unsigned v=n%(i==2?100:60),x=67-3*i;
        cell(x,TITLE_ROW,'0'+v%10,WHITE,NIGHT);
        cell(x-1,TITLE_ROW,'0'+v/10,WHITE,NIGHT);
        if (i<2) cell(x-2,TITLE_ROW,':',STEEL,NIGHT);
        n/=60;
    }
}
static void wallpaper_draw(void) {
    fill(0,TITLE_ROW,70,1,NIGHT);
    label(2,TITLE_ROW,"LAB 12",MINT,NIGHT);
    label(12,TITLE_ROW,screen==FILES?"Files":"Desktop",WHITE,NIGHT);
    clock_bar();
    // FF20 is the transparent desktop background. File windows keep their
    // original static backdrop, including when opened directly from the shell.
    if (screen==HOME_SCREEN) fill(0,0,70,27,SNOW);
    else for (unsigned y=0;y<29;++y)
        for (unsigned x=0;x<70;++x) TEXT_CELLS[(y<<7)+x]=wallpaper[y][x];
}
static void card(unsigned i) {
    static const char *const labels[]={"Files","Terminal","Monitor","Trace","Devices","Display","Audio","2048"};
    static const unsigned char colors[]={GOLD,MINT,CORAL,ICE,LILAC,GOLD,MINT,CORAL};
    unsigned x=i>=6?30:3+14*(i&1),y=4+7*(i>=6?i-6:i>>1),bg=i==app?MINT:NIGHT;
    fill(x+1,y+1,12,6,SHADOW);
    fill(x,y,12,6,bg);
    cell(x+1,y,'1'+i,i==app?NIGHT:colors[i],bg);
    for (unsigned j=0;j<8;++j)
        cell(x+4+(j&3),y+1+(j>>2),icons[i][j],i==app?NIGHT:colors[i],bg);
    label(x+(12-len(labels[i]))/2,y+4,labels[i],i==app?NIGHT:WHITE,bg);
}
static void motion(unsigned pulse) {
    label(31,28,still?"W   Play  ":"W   Pause ",GOLD,NIGHT);
    VGA_CURSOR=VGA_ENABLED|VGA_HIDE_CURSOR|VGA_MASCOT|(still?VGA_PAUSE_BG:0)|pulse;
}
static void home(void) {
    screen=HOME_SCREEN;
    wallpaper_draw();
    label(3,2,"  APPLICATIONS  ",WHITE,NIGHT);
    for (unsigned i=0;i<8;++i) card(i);
    fill(0,27,70,2,NIGHT);
    label(3,27,"Arrows / Tab   Select        Enter   Launch        Esc   Terminal",MINT,NIGHT);
    label(3,28,"F Files    A Audio   G GIF                T Exit     1-8 Launch",ICE,NIGHT);
    motion(0);
}
// Tile Garden. Store powers of two as exponents, zero denotes open ground.
static unsigned char tiles[16];
static unsigned score, peak, seed, held, ended;
static void plant(void) {
    seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
    unsigned n=0;
    for (unsigned i=0;i<16;++i) if (!tiles[i]) ++n;
    if (!n) return;
    unsigned slot=seed%n;
    for (unsigned i=0;i<16;++i) if (!tiles[i] && !slot--) {
        unsigned v=1+((seed>>29)==0);
        tiles[i]=v;
        if (peak<v) peak=v;
        return;
    }
}
static int slide(unsigned dir) {
    // Read each lane from its leading edge. Consume each pair only once.
    int changed=0, step=dir<8?4:1;
    int back=dir==4 || dir==16;
    for (int lane=0;lane<4;++lane) {
        int base=step==4?lane:lane*4;
        if (back) base+=3*step;
        int stride=back?-step:step;
        unsigned char line[4];
        unsigned n=0,k=0;
        for (int j=0;j<4;++j) {
            unsigned v=tiles[base+j*stride];
            if (v) line[n++]=v;
        }
        for (int j=0;j<4;++j) {
            unsigned v=k<n?line[k++]:0;
            if (k<n && line[k]==v) {
                ++k; ++v; score+=1u<<v;
                if (v>peak) peak=v;
            }
            int pos=base+j*stride;
            if (tiles[pos]!=v) changed=1;
            tiles[pos]=v;
        }
    }
    return changed;
}
static int blocked(void) {
    for (unsigned i=0;i<16;++i)
        if (!tiles[i] || ((i&3) && tiles[i]==tiles[i-1]) ||
            (i>=4 && tiles[i]==tiles[i-4])) return 0;
    return 1;
}
static void garden_draw(void) {
    static const unsigned char shade[]={BLUE,ICE,MINT,GOLD,CORAL,LILAC,ROSE,GREEN,PURPLE,STEEL,PLUM,GOLD};
    for (unsigned i=0;i<16;++i) {
        unsigned x=4+10*(i&3),y=3+6*(i>>2),v=tiles[i],bg=shade[v];
        fill(x,y,9,5,bg);
        if (v) {
            static const char *const faces[]={"","2","4","8","16","32","64","128","256","512","1024","2048"};
            const char *s=faces[v];
            label(x+(10-len(s))/2,y+2,s,v>=6 && v<11?WHITE:NIGHT,bg);
        }
    }
    fill(47,4,20,21,NIGHT);
    label(48,4,"SCORE",MINT,NIGHT); number(64,6,score,NIGHT);
    label(48,9,"PEAK",GOLD,NIGHT); number(64,11,1u<<peak,NIGHT);
    label(48,15,ended?(peak==11?"GARDEN BLOOMS":"NO MOVES"):"GOAL   2048",ended?GOLD:WHITE,NIGHT);
    if (!ended) label(48,17,"Arrows / WASD",ICE,NIGHT);
    label(48,19,ended?"CENTER  Restart":"D-PAD   Move",ICE,NIGHT);
    label(48,21,"R       Restart",ICE,NIGHT);
    label(48,23,"Esc     Desktop",ICE,NIGHT);
}
static void garden_open(void) {
    screen=GARDEN;
    VGA_CURSOR=VGA_ENABLED|VGA_HIDE_CURSOR;
    fill(0,0,70,29,NIGHT);
    fill(0,TITLE_ROW,70,1,NIGHT);
    label(3,TITLE_ROW,"MYOS   /   TILE GARDEN",MINT,NIGHT);
    fill(3,2,41,25,SHADOW);
    held=REG32(0x00700004);
    seed=MILLIS|1;
    score=peak=ended=0;
    for (unsigned i=0;i<16;++i) tiles[i]=0;
    plant(); plant();
    garden_draw();
}
static void garden_move(unsigned b) {
    if (ended) { if (b==1) garden_open(); return; }
    if (b==1 || !slide(b)) return;
    if (peak<11) plant();
    ended=peak==11 || blocked();
    garden_draw();
}
static void garden_poll(void) {
    unsigned b=REG32(0x00700004), prior=held;
    held=b;
    if (!b || prior || (b&(b-1))) return;
    garden_move(b);
}
static void message(const char *s) {
    fill(3,22,64,1,NIGHT);
    label(4,22,s,GOLD,NIGHT);
}
static void row(unsigned i) {
    static const char *const tags[]={"Text","Folder","Image","Video","Code"};
    static const unsigned char colors[]={ICE,GOLD,MINT,CORAL,LILAC};
    unsigned y=6+i,bg=selected==i?MINT:BLUE;
    fill(3,y,64,1,bg);
    unsigned fg=selected==i?NIGHT:colors[types[i]];
    label(4,y,types[i]==FOLDER?"[+]":" - ",fg,bg);
    for (unsigned j=0;names[i][j] && j<47;++j)
        cell(9+j,y,names[i][j],selected==i?NIGHT:WHITE,bg);
    if (len(names[i])>47) label(56,y,"...",fg,bg);
    label(59,y,tags[types[i]],fg,bg);
}
static void detail(void) {
    fill(3,21,64,1,NIGHT);
    if (count) label(4,21,names[selected],WHITE,NIGHT);
    message(clip[0]?(cut?"Cut file   Ctrl+V to move":"Copied file   Ctrl+V to paste"):
            "Enter open   Backspace parent   F refresh   Esc back");
}
static void window(void) {
    fill(2,2,66,25,SHADOW);
    fill(1,1,66,25,BLUE);
    fill(1,1,66,3,NIGHT);
    label(3,1,"FILES",MINT,NIGHT);
    label(12,1,"1 Root    2 Notes    3 Media    4 Source",ICE,NIGHT);
    number(60,1,total,NIGHT); label(61,1," items",ICE,NIGHT);
    unsigned n=len(dir);
    label(3,3,n>61?"...":" > ",MINT,NIGHT);
    label(6,3,n>61?dir+n-61:dir,WHITE,NIGHT);
    label(4,4,"     NAME",MINT,BLUE); label(59,4,"TYPE",MINT,BLUE);
    if (count) {
        number(42,4,start+1,BLUE); label(43,4," - ",ICE,BLUE);
        number(51,4,start+count,BLUE);
    }
    for (unsigned i=0;i<count;++i) row(i);
    if (!count) label(24,12,"No files to display",ICE,BLUE);
    fill(2,21,65,2,NIGHT);
    detail();
    label(3,24,"N New file   D Folder   R Rename   Del Remove   PgUp/Dn Page",WHITE,BLUE);
    label(3,25,"Ctrl+C/X/V Copy/Cut/Paste    E Edit    I View    P Play",ICE,BLUE);
    VGA_CURSOR=VGA_ENABLED|VGA_HIDE_CURSOR;
}
// Only one overlay owns the hidden text columns. Return them to the
// terminal while a child application is using its own overlay.
static void park(void) {
    for (unsigned i=0;i<35;++i) header[i]=TEXT_WORDS[(TITLE_ROW<<6)+i];
    term_overlay(1);
}
static void restore(void) {
    for (unsigned i=0;i<35;++i) TEXT_WORDS[(TITLE_ROW<<6)+i]=header[i];
    term_overlay(0);
}
static void leave(void) { restore(); screen=0; }
static unsigned put(unsigned i,const char *s) {
    while (*s) net_data[i++]=*s++;
    return i;
}
static void request(unsigned op,unsigned n) {
    if (!net_file_request(op,n)) { message("Offline or busy. F retry    Esc back"); return; }
    waiting=op;
    message(op==DIRECTORY?"Reading directory...":"Waiting for host...");
}
static void browse(const char *p,unsigned offset) {
    target=offset; last_on_page=0;
    for (unsigned i=0;i<4;++i) net_data[3-i]=offset>>(8*i);
    request(DIRECTORY,put(4,p));
}
static void files(void) {
    screen=FILES;
    wallpaper_draw(); window();
    browse(dir,start);
}
static int join(const char *base,const char *name) {
    unsigned n=len(base);
    if (n+(n>1)+len(name)>255) { message("Path too long"); return 0; }
    copy(path,base);
    if (n>1) path[n++]='/';
    copy(path+n,name);
    return 1;
}
static void open_file(unsigned type) {
    if (net_busy() || (REG32(0x00500000)&3)!=3) { message("Offline or busy"); return; }
    restore(); child=1;
    if (type==IMAGE || type==VIDEO) {
        child=2;
        media_command(type==IMAGE?"view":"play",path);
    }
    else fs_command("edit",path);
}
static void launch(void) {
    if (app==7) { garden_open(); return; }
    if (app==6) { music_open(); return; }
    if (!app) { files(); return; }
    if (app==1) { leave(); return; }
    restore(); child=1;
    if (app==2) perf_open();
    if (app==3) trace_latest();
    if (app==4) devices_command("io","watch");
    if (app==5) media_command("bars","");
}
void desktop_open(int manager,const char *arg) {
    const char *error=0;
    if (!manager && *arg) error="Usage: desktop";
    else if (net_busy() || fs_busy() || ask_busy()) error="Busy";
    else if (!*arg) copy(dir,fs_cwd());
    else {
        unsigned n=fs_request_path(arg,0);
        if (!n) error="Path too long";
        else { for (unsigned i=0;i<n;++i) dir[i]=net_data[i]; dir[n]=0; }
    }
    if (error) { term_print(error,ERROR_TEXT); term_newline(); return; }
    app=child=count=total=start=selected=waiting=dialog=clip[0]=0;
    direct=manager;
    term_prompt(); park();
    if (manager) files(); else home();
}
int desktop_active(void) { return screen!=0; }
static void prompt(void) {
    static const char *const titles[]={"","New text file","Create folder","Rename file","Paste as","Delete this file?  Y / N"};
    fill(2,10,66,5,SHADOW);
    fill(1,9,66,5,NIGHT);
    label(3,10,titles[dialog],dialog==CONFIRM?CORAL:MINT,NIGHT);
    if (dialog!=CONFIRM) label(26,10,"Ctrl+A clear   Enter OK   Esc cancel",ICE,NIGHT);
    label(3,12,input,WHITE,NIGHT);
    if (dialog!=CONFIRM) cell(3+used,12,'_',MINT,NIGHT);
}
static void begin(unsigned action,const char *s) {
    dialog=action; copy(input,s); used=len(input); prompt();
}
static void accept(void) {
    if (!used || input[0]==' ' || input[used-1]=='.' || input[used-1]==' ') {
        message("Enter a name without leading spaces or trailing dots"); return;
    }
    if (!join(dir,input)) return;
    unsigned action=dialog;
    dialog=0; window();
    if (action==NEW_FILE) { open_file(TEXT); return; }
    if (action==NEW_FOLDER) { request(MKDIR,put(0,path)); return; }
    unsigned n;
    if (action==RENAME) {
        if (!join(dir,names[selected])) return;
        n=put(0,path);
        if (!join(dir,input)) return;
    } else n=put(0,clip);
    net_data[n++]=0;
    pasted=action==PASTE;
    request(action==RENAME || cut?MOVE:COPY,put(n,path));
}
static void edit_name(unsigned k,unsigned ch,unsigned ctrl) {
    if (k==ESC || (ctrl && ch=='c') || (dialog==CONFIRM && ch=='n')) {
        if (dialog==CONFIRM) net_file_abort();
        dialog=0; window(); return;
    }
    if (dialog==CONFIRM) {
        if (ch=='y' && !ctrl) {
            dialog=0; window();
            for (unsigned i=0;i<4;++i) net_data[i]=ticket[i];
            request(DELETE_FILE,4);
        }
        return;
    }
    if (k=='\r') { accept(); return; }
    if (ctrl && ch=='a') used=0;
    else if (k=='\b' && used) --used;
    else if (!ctrl && k>=32 && k<=126 && k!='/' && k!='\\' && used<MAX_NAME) input[used++]=k;
    else return;
    input[used]=0;
    fill(3,12,62,1,NIGHT); label(3,12,input,WHITE,NIGHT); cell(3+used,12,'_',MINT,NIGHT);
}

static void manage(unsigned k,unsigned ch,unsigned ctrl) {
    if (waiting) {
        if ((k==ESC || (ctrl && ch=='c')) && (waiting==DIRECTORY || waiting==REMOVE)) {
            net_file_abort(); waiting=0; message("Cancelled");
        }
        return;
    }
    if (dialog) { edit_name(k,ch,ctrl); return; }
    if (k==ESC || (ctrl && ch=='c' && !count)) {
        if (direct) leave(); else home();
        return;
    }
    if (ctrl && ch=='v') {
        if (!clip[0]) { message("No file copied"); return; }
        unsigned n=len(clip);
        while (n && clip[n-1]!='/') --n;
        begin(PASTE,clip+n); return;
    }
    if (!ctrl && k>='1' && k<='4') {
        static const char *const shortcuts[]={"/","/notes","/media","/src"};
        browse(shortcuts[k-'1'],0); return;
    }
    if (k=='\b' || k==LEFT) {
        unsigned n=len(dir);
        while (n>1 && dir[n-1]!='/') --n;
        if (n>1) --n;
        copy(path,dir); path[n]=0; browse(path,0); return;
    }
    if (!ctrl && ch=='f') { browse(dir,start); return; }
    if (!ctrl && (ch=='n' || ch=='d')) { begin(ch=='n'?NEW_FILE:NEW_FOLDER,""); return; }
    if (!count) return;
    if (ctrl && (ch=='c' || ch=='x')) {
        if (types[selected]==FOLDER) { message("Select a file"); return; }
        if (join(dir,names[selected])) { copy(clip,path); cut=ch=='x'; detail(); }
        return;
    }
    if (ctrl) return;
    if ((k==KEY_PAGE_UP || (k==UP && !selected)) && start) {
        browse(dir,start-PAGE);
        last_on_page=k==UP;
        return;
    }
    if ((k==KEY_PAGE_DOWN || (k==DOWN && selected+1==count)) && start+count<total) {
        browse(dir,start+PAGE); return;
    }
    unsigned prev=selected;
    if (k==UP && selected) --selected;
    else if (k==DOWN && selected+1<count) ++selected;
    else if (k==HOME) selected=0;
    else if (k==END) selected=count-1;
    else {
        if (!join(dir,names[selected])) return;
        if (types[selected]==FOLDER) {
            if (k=='\r' || k==RIGHT) browse(path,0);
            else message("Enter opens a folder. Select a file for this action.");
        } else if (k=='\r' || k==RIGHT) open_file(types[selected]);
        else if (ch=='e' || ch=='i' || ch=='p') open_file(ch=='e'?TEXT:ch=='i'?IMAGE:VIDEO);
        else if (ch=='r') begin(RENAME,names[selected]);
        else if (k==DELETE_KEY) request(REMOVE,put(0,path));
        return;
    }
    row(prev); row(selected); detail();
}
int desktop_key(unsigned event) {
    if (!screen) return 0;
    if (child) {
        if (!devices_key(event) && !perf_key(event) && !trace_key(event) &&
            !media_key(event)) fs_key(event);
        return 1;
    }
    unsigned k=event&255,ch=k|32,old=app;
    if (screen==GARDEN) {
        if (k==ESC || ((event&CTRL) && ch=='c')) home();
        else if (!(event&CTRL)) {
            if (ch=='r') garden_open();
            else if (k==UP || ch=='w') garden_move(2);
            else if (k==DOWN || ch=='s') garden_move(4);
            else if (k==LEFT || ch=='a') garden_move(8);
            else if (k==RIGHT || ch=='d') garden_move(16);
        }
    }
    else if (screen==FILES) manage(k,ch,event&CTRL);
    else if (k==ESC || (!(event&CTRL) && ch=='t') || ((event&CTRL) && ch=='c')) leave();
    else if (ch=='g' && !(event&CTRL)) motion(VGA_REACTION);
    else if (ch=='w' && !(event&CTRL)) { still^=1; motion(0); }
    else if ((ch=='a' || k=='7') && !(event&CTRL)) music_open();
    else if (!(event&CTRL) && (k=='\r' || ch=='f' || (k>='1' && k<='8'))) {
        if (ch=='f') app=0;
        else if (k!='\r') app=k-'1';
        launch();
    } else {
        if (k==LEFT || k==RIGHT) {
            if (app>=6) app=2*(app-6)+(k==LEFT);
            else if (app<4 && (app&1)==(k==RIGHT)) app=6+(app>>1);
            else app^=1;
        }
        else if (app>=6 && (k==UP || k==DOWN)) app^=1;
        else if (k==UP) app=(app+4)%6;
        else if (k==DOWN) app=(app+2)%6;
        else if (k=='\t') app=(app+((event&SHIFT)?7:1))&7;
        else return 1;
        card(old); card(app);
    }
    return 1;
}
// Validate the entire page before replacing the current selection.
static int directory(void) {
    if (net_length<6 || net_data[4]!='/') return 0;
    unsigned size=0;
    for (unsigned i=0;i<4;++i) size=(size<<8)|net_data[i];
    if (size>0x7fffffffu) return 0;
    unsigned off=4,at[PAGE+1],width[PAGE+1],parts=0;
    for (unsigned i=4;i<=net_length;++i) {
        if (i==net_length || net_data[i]=='\n') {
            unsigned n=i-off;
            if (i==net_length && !n) break;
            if (!n || parts>PAGE || n>(parts?MAX_NAME+1:255)) return 0;
            if (parts && n>MAX_NAME && net_data[i-1]!='/') return 0;
            if (parts && n==1 && net_data[off]=='/') return 0;
            at[parts]=off; width[parts++]=n; off=i+1;
        } else if (net_data[i]<32 || net_data[i]>126 ||
                   (parts && net_data[i]=='/' && i+1<net_length && net_data[i+1]!='\n')) return 0;
    }
    unsigned expected=size>target?size-target:0;
    if (!parts || parts-1!=(expected>PAGE?PAGE:expected)) return 0;
    if (target && !expected) { browse(dir,0); return 1; }
    unsigned same_dir=len(dir)==width[0];
    for (unsigned j=0;same_dir && j<width[0];++j)
        if (dir[j]!=net_data[at[0]+j]) same_dir=0;
    for (unsigned i=0;i<parts;++i) {
        char *dest=i?names[i-1]:dir;
        unsigned n=width[i],folder=i && net_data[at[i]+n-1]=='/';
        n-=folder;
        for (unsigned j=0;j<n;++j) dest[j]=net_data[at[i]+j];
        dest[n]=0;
        if (i) types[i-1]=folder?FOLDER:kind(dest);
    }
    if (last_on_page && parts>1) selected=parts-2;
    else if (!same_dir || start!=target || selected>=expected) selected=0;
    start=target; total=size; count=parts-1;
    window(); return 1;
}
void desktop_poll(void) {
    if (!screen) return;
    if (screen==GARDEN) { garden_poll(); return; }
    if (child) {
        if (trace_active() || devices_active() || perf_active() || media_active() || fs_busy()) return;
        // A monitor network test can finish after its window is closed.
        if (net_ready() || (screen==HOME_SCREEN && app==2 && net_busy())) {
            screen=child=0; return;
        }
        if (net_busy()) return;
        unsigned closed=child;
        child=0; park();
        if (screen==FILES) {
            const char *error=closed==2 ? media_error():fs_open_error();
            if (*error) { wallpaper_draw(); window(); message(error); }
            else files();
        } else home();
        return;
    }
    if (last_time!=TIMER_SECONDS || last_session!=net_session()) clock_bar();
    if (!waiting) return;
    int result=net_file_result();
    if (!result) return;
    unsigned op=waiting; waiting=0;
    if (result<0) { message((const char *)net_data); return; }
    if (op==DIRECTORY) {
        if (!directory()) message("Bad directory page");
    } else if (op==REMOVE) {
        if (!join(dir,names[selected]) || net_length!=4+len(path)) { message("Invalid removal"); return; }
        for (unsigned i=0;path[i];++i)
            if (net_data[i+4]!=path[i]) { message("Wrong file"); return; }
        for (unsigned i=0;i<4;++i) ticket[i]=net_data[i];
        begin(CONFIRM,names[selected]);
    } else {
        // A rename or removal unrelated to the copied file keeps the clipboard.
        if (op==MOVE && pasted) clip[0]=0;
        else if ((op==MOVE || op==DELETE_FILE) && clip[0] && join(dir,names[selected])) {
            unsigned i=0;
            while (clip[i] && clip[i]==path[i]) ++i;
            if (!clip[i] && !path[i]) clip[0]=0;
        }
        browse(dir,start);
    }
}
