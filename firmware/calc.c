#include "shell.h"

// Recursive descent with bounded stack use. Products of two int32s fit in int64.
struct parser { const char *p, *error; };
static char peek(struct parser *s) {
    while (*s->p==' ') ++s->p;
    return *s->p;
}
static int32_t checked(struct parser *s,int64_t v) {
    if (v>INT32_MAX || v<INT32_MIN) { s->error="Integer overflow"; return 0; }
    return (int32_t)v;
}
static int32_t expr(struct parser *s,unsigned depth);
static int32_t atom(struct parser *s,unsigned depth) {
    int neg=0;
    while (peek(s)=='-' || peek(s)=='+') if (*s->p++=='-') neg=!neg;
    int64_t n=0;
    if (peek(s)=='(') {
        if (depth>=16) { s->error="Too many parentheses"; return 0; }
        ++s->p;
        n=expr(s,depth+1);
        if (s->error) return 0;
        if (peek(s)!=')') { s->error="Expected )"; return 0; }
        ++s->p;
    } else {
        if (peek(s)<'0' || peek(s)>'9') { s->error="Expected number"; return 0; }
        while (*s->p>='0' && *s->p<='9') {
            n=n*10+(*s->p++-'0');
            if (n>2147483648LL) { s->error="Integer overflow"; return 0; }
        }
    }
    return checked(s,neg ? -n:n);
}
static int32_t product(struct parser *s,unsigned depth) {
    int32_t v=atom(s,depth);
    while (!s->error) {
        char op=peek(s);
        if (op!='*' && op!='/' && op!='%') break;
        ++s->p;
        int32_t b=atom(s,depth);
        if (s->error) break;
        if (op=='*') v=checked(s,(int64_t)v*b);
        else if (!b) s->error="Division by zero";
        else if (v==INT32_MIN && b==-1) {
            if (op=='/') s->error="Integer overflow";
            else v=0;
        } else v=op=='/' ? v/b : v%b;
    }
    return v;
}
static int32_t expr(struct parser *s,unsigned depth) {
    int32_t v=product(s,depth);
    while (!s->error) {
        char op=peek(s);
        if (op!='+' && op!='-') break;
        ++s->p;
        int64_t b=product(s,depth);
        if (!s->error) v=checked(s,op=='+' ? v+b : v-b);
    }
    return v;
}
const char *calculate(const char *input,int32_t *result) {
    struct parser s={input,0};
    *result=expr(&s,0);
    if (s.error) return s.error;
    return peek(&s) ? "Unexpected character":0;
}
