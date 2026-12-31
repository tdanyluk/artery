// The compiler emits calls to this for 128-bit division, and neither Blood nor Microsoft's libraries have it.
unsigned __int128 __udivti3(unsigned __int128 n, unsigned __int128 d) {
    unsigned long long nh = (unsigned long long)(n >> 64), nl = (unsigned long long)n;
    unsigned long long dh = (unsigned long long)(d >> 64), dl = (unsigned long long)d;
    if (dh == 0) {
        // `/` traps on a zero divisor, as the caller expects.
        unsigned long long qh = nh / dl, r = nh % dl, ql;
        __asm__("divq %4" : "=a"(ql), "=d"(r) : "a"(nl), "d"(r), "r"(dl) : "cc");
        return (unsigned __int128)qh << 64 | ql;
    }
    if (d > n) return 0;
    int shift = __builtin_clzll(dh) - __builtin_clzll(nh);
    unsigned long long q = 0;
    d <<= shift;
    for (; shift >= 0; --shift, d >>= 1) {
        q <<= 1;
        if (n >= d) { n -= d; q |= 1; }
    }
    return q;
}
