int main(void) {
    int a = -123, b = 10;
    unsigned u = 65530U;
    if (a / b != -12 || a % b != -3 || a * b != -1230 || a >> 3 != -16)
        return __LINE__;
    if (u + 7 != 1 || u / 13 != 5040 || u % 13 != 10 || u >> 15 != 1 || u < 32768U)
        return __LINE__;
    if ((long)a != -123L || (long)u != 65530L)
        return __LINE__;

    long n = -200003L;
    if (n / 61 != -3278L || n % 61 != -45L || n >> 16 != -4L || n >= 0)
        return __LINE__;
    if (n * -10L != 2000030L || n + 200004L != 1 || 1L - n != 200004L)
        return __LINE__;

    unsigned long x = 0xfedcba98UL;
    if (x / 70001UL != 61083UL || x % 70001UL != 7469UL || x < 0x80000000UL)
        return __LINE__;
    if (x >> 20 != 0xfedUL || x << 16 != 0xba980000UL || (unsigned)x != 0xba98U)
        return __LINE__;
    long min = -2147483647L - 1;
    if (min / -65536L != 32768L || min % -65536L != 0 || min >> 31 != -1)
        return __LINE__;
    if (n / -61 != 3278L || n % -61 != -45L || (unsigned long)a != 0xffffff85UL)
        return __LINE__;
    return 0;
}
