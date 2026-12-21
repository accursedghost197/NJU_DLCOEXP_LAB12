#ifndef LAB12_PROGRAM_H
#define LAB12_PROGRAM_H
// The host additionally rejects reserved Windows device names.
static inline unsigned program_name(const char *s) {
    unsigned n=0;
    while (s[n]) {
        unsigned c=s[n];
        if (n>=31 || !((c>='a' && c<='z') || (c>='A' && c<='Z') ||
            c=='_' || (n && ((c>='0' && c<='9') || c=='-')))) return 0;
        ++n;
    }
    return n;
}
#endif
