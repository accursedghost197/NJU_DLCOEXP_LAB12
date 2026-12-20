#include <stdio.h>
#include <assert.h>
#include "../../firmware/shell.h"
static void check(const char *s,int32_t expected) {
    int32_t n;
    assert(!calculate(s,&n) && n==expected);
}
int main(void) {
    int32_t n;
    check("(9+6*6)-3",42);
    check("9-6-3",0);
    check("- ( -23 / 5) + -23%5",1);
    check("-2147483648",INT32_MIN);
    check("(-2147483648)%(-1)",0);
    check("46340*46340",2147395600);
    const char *bad[]={"","()","2(3)","3/0","5%0","4 +","(3","x","1 2","2147483648",
        "9999999999999","-2147483648/-1","2147483647+1","46341*46341","1/(-2+2)"};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;++i) assert(calculate(bad[i],&n));
    puts("PASS calc precedence, unary signs, nesting, range and zero divisors");
}
