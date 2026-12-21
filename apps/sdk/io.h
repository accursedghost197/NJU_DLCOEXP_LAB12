#pragma once
#ifdef __cplusplus
// Both int main() and the original entry share the startup ABI.
extern "C" int app_main();

// The ROM drains the bounded output port after the application stops.
inline void put_char(char c) {
    *reinterpret_cast<volatile unsigned *>(0x00600004u) = static_cast<unsigned char>(c);
}
inline void print(const char *s) {
    while (*s) put_char(*s++);
}
inline void print_int(int value) {
    static const unsigned powers[] = {
        1000000000,100000000,10000000,1000000,100000,10000,1000,100,10,1
    };
    unsigned n = static_cast<unsigned>(value);
    if (value < 0) { put_char('-'); n = 0u - n; }
    bool started = false;
    for (unsigned p : powers) {
        char digit = '0';
        while (n >= p) { n -= p; ++digit; }
        if (started || digit != '0' || p == 1) {
            started = true;
            put_char(digit);
        }
    }
}

// Board I/O is restricted to these aligned 32-bit accesses by the loader.
enum : unsigned { BTN_C=1, BTN_U=2, BTN_D=4, BTN_L=8, BTN_R=16 };
inline unsigned read_switches() { return *reinterpret_cast<volatile unsigned *>(0x00700000u); }
inline unsigned read_buttons() { return *reinterpret_cast<volatile unsigned *>(0x00700004u); }
inline unsigned read_leds() { return *reinterpret_cast<volatile unsigned *>(0x00700008u); }
inline void set_leds(unsigned bits) {
    *reinterpret_cast<volatile unsigned *>(0x00700008u)=bits;
}
inline void set_hex(unsigned value, unsigned dots=0, unsigned enable=255) {
    *reinterpret_cast<volatile unsigned *>(0x0070000cu)=value;
    *reinterpret_cast<volatile unsigned *>(0x00700010u)=((dots&255)<<8)|(enable&255);
}
inline void display_off() {
    *reinterpret_cast<volatile unsigned *>(0x00700010u)=0;
}
inline unsigned button_hits() { return *reinterpret_cast<volatile unsigned *>(0x00700014u); }
inline void clear_hits(unsigned mask=31) {
    *reinterpret_cast<volatile unsigned *>(0x00700014u)=mask;
}
inline unsigned millis() { return *reinterpret_cast<volatile unsigned *>(0x00700018u); }
inline void delay_ms(unsigned duration) {
    const unsigned start=millis();
    while (millis()-start<duration) {}
}
#endif
