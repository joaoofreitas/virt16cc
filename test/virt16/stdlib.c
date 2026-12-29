#define VIRT16_HEAP_WORDS 32
#include <stdlib.h>

int main(void) {
    if (malloc(0) || malloc(32) || malloc(65535U))
        return 1;
    unsigned int *a = malloc(7);
    unsigned int *b = malloc(8);
    unsigned int *c = malloc(6);
    if (!a || !b || !c || a == b || b == c)
        return 2;
    free(b);
    free(a);
    unsigned int *joined = malloc(15);
    if (joined != a)
        return 3;
    free(c);
    free(joined);
    unsigned int *whole = malloc(31);
    if (!whole || malloc(1))
        return 4;
    free(whole);
    free(NULL);

    unsigned char *p = calloc(4, 3);
    if (!p || calloc(65535U, 2))
        return 5;
    for (int i = 0; i < 12; ++i) {
        if (p[i])
            return 6;
        p[i] = i + 1;
    }
    unsigned char *grown = realloc(p, 16);
    if (!grown)
        return 7;
    for (int i = 0; i < 12; ++i)
        if (grown[i] != i + 1)
            return 8;
    if (realloc(grown, 32) || grown[11] != 12 || realloc(grown, 4) != grown)
        return 9;
    if (realloc(grown, 0))
        return 10;
    p = realloc(NULL, 31);
    if (!p)
        return 11;
    free(p);

    char *end;
    const char *input = "  -0x80tail";
    if (strtol(input, &end, 0) != -128 || *end != 't')
        return 12;
    input = "0xZ";
    if (strtol(input, &end, 0) != 0 || end != input + 1)
        return 13;
    input = "  -x";
    if (strtol(input, &end, 10) != 0 || end != input)
        return 14;
    if (strtol("z!", &end, 36) != 35 || *end != '!')
        return 15;
    if (strtoul("0377!", &end, 0) != 255 || *end != '!')
        return 24;
    errno = 0;
    if (strtol("-2147483648", &end, 10) != LONG_MIN || *end || errno)
        return 16;
    if (strtol("2147483648!", &end, 10) != LONG_MAX || *end != '!' || errno != ERANGE)
        return 17;
    errno = 0;
    if (strtol("-2147483649", &end, 10) != LONG_MIN || *end || errno != ERANGE)
        return 18;
    errno = 0;
    if (strtoul("4294967295", &end, 10) != ULONG_MAX || *end || errno)
        return 19;
    if (strtoul("4294967296x", &end, 10) != ULONG_MAX || *end != 'x' || errno != ERANGE)
        return 20;
    errno = 0;
    if (strtoul("-1", &end, 10) != ULONG_MAX || *end || errno)
        return 21;
    if (atoi(" -42x") != -42 || atol("123456") != 123456L)
        return 22;
    errno = 0;
    if (strtol("1", &end, 1) != 0 || errno != EINVAL)
        return 23;
    return 0;
}
