#include "io.h"

// Four-second interactive example. Center exits early, preserving outputs.
int main() {
    clear_hits();
    const unsigned start=millis();
    do {
        const unsigned sw=read_switches();
        const unsigned buttons=read_buttons();
        set_leds(sw);
        set_hex((button_hits()<<24) | (buttons<<16) | sw, 0x28);
        if (buttons & BTN_C) break;
    } while (millis()-start<4000);
    print("Panel done");
    return 0;
}
