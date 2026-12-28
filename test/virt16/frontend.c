#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#if !defined(__virt16b__) || defined(__x86_64__) || __STDC_HOSTED__
#error wrong target
#endif
#if CHAR_BIT != 16 || (1 << 16) != 65536 || 0xffff + 1 != 65536
#error wrong preprocessor integer widths
#endif

struct layout { char a; long b; unsigned : 0; int c; };
static wchar_t text[] = "a" L"\x1234" "b";
static char joined[] = "\x1234" "b" "\xffff";
static char *literal = "\x4567";
static unsigned long wide[] = U"\U0001F642" "!";
static uint32_t values[] = {UINT32_MAX, UINT16_MAX + 1U, 65535 + 1};
static int twice();
static int twice(int x) { return x * 2; }
extern int initialized = 42;
int tentative[];
int tentative[3];
static int accepts_array(int (*p)[3]);
static int accepts_array(int (*p)[3]) { return (*p)[2]; }

#line 100 "target.c"
int main(void) {
    if (__FILE__[6] != '.' || __func__[3] != 'n' || __FUNCTION__[4])
        return __LINE__;
    tentative[2] = initialized;
    if (accepts_array(&tentative) != 42)
        return __LINE__;
    char s[] = "\x1234";
    if (sizeof(s) != 2 || s[0] != 0x1234 || s[1] || *literal != 0x4567 ||
        joined[0] != 0x1234 || joined[1] != 'b' || joined[2] != -1 || joined[3])
        return __LINE__;
    if (sizeof(32767) != 1 || sizeof(32768) != 2 || sizeof(0xffff) != 1 ||
        sizeof(65536U) != 2 || sizeof(1LL) != 4 || sizeof(size_t) != 1)
        return __LINE__;
    if (values[0] != 0xffffffffUL || values[1] || values[2] != 65536L)
        return __LINE__;
    if (sizeof(text) != 4 || text[1] != 0x1234 || text[2] != 'b' || text[3])
        return __LINE__;
    if (sizeof(wide) != 6 || wide[0] != 0x1f642UL || wide[1] != '!' || wide[2])
        return __LINE__;
    if (offsetof(struct layout, c) != 3 || sizeof(struct layout) != 4)
        return __LINE__;
    _Bool b = 65536L;
    long n = 65536L;
    if (b + 2 != 3 || !n || !(n && twice(3) == 6))
        return __LINE__;
    switch (n) {
    case 0: return __LINE__;
    case 65536L: return 0;
    default: return __LINE__;
    }
}
