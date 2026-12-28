#include <stdio.h>

int check(const char *expected) {
    unsigned int *buf = (unsigned int *)VIRT16_CON;
    for (int i = 0; expected[i]; ++i)
        if (buf[i] != expected[i])
            return 0;
    return 1;
}

int main(void) {
    VIRT16_CON = 0x8000;
    virt16_clear();
    if (printf("%d %i %u", -32768, 0, 65535U) != 14 ||
        !check("-32768 0 65535"))
        return 1;
    virt16_clear();
    if (printf("%ld %lu", (-2147483647L - 1), 4294967295UL) != 22 ||
        !check("-2147483648 4294967295"))
        return 2;
    virt16_clear();
    if (printf("%04x %X %o %% %c", 42U, 255U, 8U, 'A') != 14 ||
        !check("002a FF 10 % A"))
        return 3;
    virt16_clear();
    if (printf("%05d %4.2s", -12, "hello") != 10 ||
        !check("-0012   he"))
        return 4;
    virt16_clear();
    if (printf("%.s%3c", "hidden", 'Z') != 3 || !check("  Z"))
        return 5;
    if (printf("%f", 0) != -1 || printf("%ld", 1L) != 1)
        return 6;
    return 0;
}
