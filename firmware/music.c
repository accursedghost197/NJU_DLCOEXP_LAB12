#include "music.h"
#include "mmio.h"
#include "net.h"
#include "terminal.h"

#define MUSIC_STATUS REG32(0x00900000u)
#define MUSIC_KEY REG32(0x00900004u)

static unsigned translate(unsigned event) {
    unsigned k=event&255;
    if (event&CTRL) return (k|32)=='c' ? 3 : 0;
    if (k==UP) return 0x82;
    if (k==DOWN) return 0x83;
    if (k==ESC) return 27;
    return k<128 ? k : 0;
}

// Audio owns a second character plane. The terminal, history and desktop
// remain intact. Only dequeue an event when the audio CPU has room for it.
void music_open(void) {
    unsigned event, status;
    MUSIC_STATUS=1;
    while (((status=MUSIC_STATUS)&1)!=0) {
        if (!(status&2) && key_poll(&event)) {
            unsigned key=translate(event);
            if (key) MUSIC_KEY=key;
        }
        net_poll();
    }
    while (key_poll(&event)) { }
}
