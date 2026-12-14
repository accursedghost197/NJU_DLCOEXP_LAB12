#include "io.h"

volatile int input = 12;
static volatile int result;

static int fib(int n) {
    int pair[2] = {0, 1};
    for (int i = 0; i < n; ++i) {
        int next = pair[0] + pair[1];
        pair[0] = pair[1];
        pair[1] = next;
    }
    return pair[0];
}

extern "C" int app_main() {
    int n = input;
    result = fib(n);
    print("fib(");
    print_int(n);
    print(") = ");
    print_int(result);
    put_char('\n');
    return 0;
}
