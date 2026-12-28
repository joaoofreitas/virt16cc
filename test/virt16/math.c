int main(void) {
    volatile int a = -7, b = 3;
    volatile unsigned int u = 65529, v = 3;
    volatile long x = -200003L, y = -10L;
    volatile unsigned long p = 0xfedcba98UL, q = 70001UL;

    if (a * b != -21 || a / b != -2 || a % b != -1)
        return 1;
    if (u * v != 65515U || u / v != 21843U || u % v != 0)
        return 2;
    if (x * y != 2000030L || x / y != 20000L || x % y != -3L)
        return 3;
    if (p * q != 0xe26a7518UL || p / q != 61083UL || p % q != 7469UL)
        return 4;
    return 0;
}
