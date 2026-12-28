/*
 * rt_div.c - division for an IHU 3.0's Cortex-A9, which has no divide instruction.
 *
 * clang calls these for / and %. Windows ARM order: divisor first; the quotient comes
 * back in r0 and the remainder in r1, which is how a 64-bit value is returned.
 * shortcut: one bit per round, fine for layout and log numbers; not for inner loops.
 */
unsigned long long __rt_udiv(unsigned d, unsigned n) {
    unsigned q = 0, r = 0;
    for (int i = 31; i >= 0; --i) {
        unsigned top = r >> 31;                 /* r can need 33 bits when d is large */
        r = r << 1 | (n >> i & 1);
        if (top || r >= d) { r -= d; q |= 1u << i; }
    }
    return (unsigned long long)r << 32 | q;
}

unsigned long long __rt_sdiv(int d, int n) {
    unsigned long long u = __rt_udiv(d < 0 ? 0u - (unsigned)d : (unsigned)d, n < 0 ? 0u - (unsigned)n : (unsigned)n);
    unsigned q = (unsigned)u, r = (unsigned)(u >> 32);
    if ((d < 0) != (n < 0)) q = 0u - q;
    if (n < 0) r = 0u - r;                      /* the remainder has the sign of n */
    return (unsigned long long)r << 32 | q;
}
