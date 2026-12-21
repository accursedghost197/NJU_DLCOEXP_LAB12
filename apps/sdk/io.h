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
#endif
