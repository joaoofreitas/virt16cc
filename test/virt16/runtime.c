#include <stdarg.h>

static long sum(int n, ...) {
    long values[n];
    va_list ap;
    va_start(ap, n);
    for (int i = 0; i < n; ++i)
        values[i] = va_arg(ap, long);
    va_end(ap);

    long result = 0;
    for (int i = n; i > 0; --i)
        result += values[i - 1];
    return sizeof(values) == 2 * n ? result : -1;
}

int main(void) {
    if (sum(4, 1L, 70000L, -2L, 65536L) != 135535L)
        return __LINE__;
    if (sum(1, -70000L) != -70000L)
        return __LINE__;
    return 0;
}
