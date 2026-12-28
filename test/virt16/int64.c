#include <stdarg.h>

unsigned long long global = 0xfedcba9876543210ULL;
int address_array[3];
int __place_9000__high_address;
long long array_address = (long long)&address_array[2];
long long signed_address = (long long)(short)&__place_9000__high_address;
unsigned long long widened_address = (unsigned long long)&address_array + 0x10000ULL;
static struct {
    signed long long signed_value : 16;
    unsigned long long unsigned_value : 16;
} fields = {-32768LL, 65535ULL};

static long long identity(long long x) {
    return x;
}

unsigned long long function_address = (unsigned long long)&identity;

static long long mixed(int first, long long value, int last) {
    return value + first + last;
}

static long long sum_variadic(int count, ...) {
    va_list ap;
    va_start(ap, count);
    long long result = 0;
    for (int i = 0; i < count; i++)
        result += va_arg(ap, long long);
    va_end(ap);
    return result;
}

int main(void) {
    long long max = 0x7fffffffffffffffLL;
    long long min = -0x7fffffffffffffffLL - 1;
    unsigned long long factor_a = 0xffffffffULL;
    unsigned long long factor_b = 0x100000001ULL;
    unsigned long long umax = 0xffffffffffffffffULL;

    if ((unsigned long long)max + 1ULL != 0x8000000000000000ULL ||
        (unsigned long long)min - 1ULL != 0x7fffffffffffffffULL)
        return __LINE__;
    if (-max != -0x7fffffffffffffffLL || (min >> 63) != -1)
        return __LINE__;
    if ((max ^ min) != -1LL || (max & min) != 0 || (max | min) != -1LL ||
        ~umax != 0)
        return __LINE__;
    if ((long long)global != -81985529216486896LL)
        return __LINE__;
    if (array_address != (long long)&address_array[2] ||
        signed_address != -28672LL ||
        widened_address != (unsigned long long)&address_array + 0x10000ULL ||
        function_address != (unsigned long long)&identity)
        return __LINE__;
    if (fields.signed_value != -32768LL || fields.unsigned_value != 65535ULL ||
        (fields.signed_value = -1LL) != -1LL ||
        (fields.unsigned_value = 32768ULL) != 32768ULL ||
        fields.signed_value != -1LL || fields.unsigned_value != 32768ULL)
        return __LINE__;
    if ((fields.signed_value += 2LL) != 1LL ||
        fields.signed_value != 1LL || fields.unsigned_value != 32768ULL)
        return __LINE__;
    if (identity(min) != min || mixed(3, 0x100000000LL, 4) != 0x100000007LL)
        return __LINE__;
    if (sum_variadic(3, 1LL, 0x100000000LL, -2LL) != 0xffffffffLL)
        return __LINE__;

    if (0x123456789abcdefLL * 16 != 0x123456789abcdef0LL)
        return __LINE__;
    if (factor_a * factor_b != umax)
        return __LINE__;
    if (min % 3 != -2)
        return __LINE__;
    unsigned long long all = umax;
    if (all / 3 != 0x5555555555555555ULL || all % 3 != 0)
        return __LINE__;
    unsigned long long high = 0x8000000000000000ULL;
    if ((long long)high >= 0 || !(high > (unsigned long long)max))
        return __LINE__;
    unsigned long long one = 1;
    if ((one << 63) != 0x8000000000000000ULL || (high >> 63) != 1)
        return __LINE__;
    unsigned long long boundary = 0x8000ULL;
    if ((boundary << 1) != 0x10000ULL ||
        (boundary << 17) != 0x100000000ULL ||
        (boundary << 33) != 0x1000000000000ULL ||
        boundary * 2ULL != 0x10000ULL)
        return __LINE__;
    unsigned long long two = 2;
    if (one / two != 0 || one % two != 1)
        return __LINE__;
    unsigned long long dividend = 0x1000000000000ULL;
    unsigned long long divisor = 0x100000001ULL;
    if (dividend / divisor != 0xffffULL || dividend % divisor != 0xffff0001ULL)
        return __LINE__;
    if ((long long)(unsigned long long)min != min ||
        (int)(0x12345678abcdefLL) != 0xcdef)
        return __LINE__;
    if ((long long)(int)-1 != -1LL ||
        (unsigned long long)(unsigned int)0xffffffffU != 0xffffULL ||
        (unsigned long long)0xffffffffUL != 0xffffffffULL)
        return __LINE__;
    if (!(0LL == 0 && (1LL << 48) && 0xffff000000000000ULL))
        return __LINE__;
    int selected = 0;
    switch (max) {
    case 0x7fffffffffffffffLL:
        selected = 1;
        break;
    case -1LL:
        selected = 2;
        break;
    }
    if (selected != 1)
        return __LINE__;
    return 0;
}
