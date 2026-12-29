#include <stdio.h>
#include <string.h>

int main(void) {
    char buf[32];
    *(unsigned int *)0x2900 = 'Q';
    if (snprintf(buf, sizeof(buf), "%s:%04x", "hi", 42U) != 7 ||
        strcmp(buf, "hi:002a") || *(unsigned int *)0x2900 != 'Q')
        return 1;
    memset(buf, 'Z', sizeof(buf));
    if (snprintf(buf, 4, "abcdef") != 6 || strcmp(buf, "abc") || buf[4] != 'Z')
        return 2;
    buf[0] = 'Z';
    if (snprintf(buf, 1, "abc") != 3 || buf[0] || buf[1] != 'b')
        return 3;
    buf[0] = 'Z';
    if (snprintf(buf, 0, "abc") != 3 || buf[0] != 'Z' ||
        snprintf(NULL, 0, "%ld", -123456L) != 7)
        return 4;
    if (snprintf(buf, sizeof(buf), "%05d %4.2s", -12, "hello") != 10 ||
        strcmp(buf, "-0012   he"))
        return 5;
    if (snprintf(buf, sizeof(buf), "%c%c%c", 'a', 0, 'b') != 3 ||
        buf[0] != 'a' || buf[1] || buf[2] != 'b' || buf[3])
        return 6;
    if (snprintf(buf, sizeof(buf), "a%f", 0) != -1 || strcmp(buf, "a") ||
        snprintf(NULL, 0, "%32768d", 0) != -1)
        return 7;
    if (snprintf(buf, sizeof(buf), "%ld %lu", (-2147483647L - 1), 4294967295UL) != 22 ||
        strcmp(buf, "-2147483648 4294967295"))
        return 8;
    return 0;
}
