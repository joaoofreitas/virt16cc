set -eu

asm=$(./chibicc -Iinclude -x c -o - - <<'EOF'
#include <limits.h>
#include <stdint.h>
#if __SIZEOF_LONG_LONG__ != 4 || __LONG_LONG_MAX__ != 9223372036854775807LL
#error incorrect predefined macros
#endif
#if (0xffffffff + 1) != 4294967296 || (0xffffffffffffffff >> 63) != 1 || \
    (0xffffffffffffffffULL / 3) != 6148914691236517205ULL || (-1LL < 1ULL)
#error incorrect preprocessor arithmetic
#endif
#if !4294967296LL
#error wide preprocessor value was truncated
#endif
#define CHECK(name, cond) typedef char name[(cond) ? 1 : -1]
#define SAME(expr, type) __builtin_types_compatible_p(typeof(expr), type)
CHECK(sizes, sizeof(long long) == 4 && sizeof(uint64_t) == 4 && sizeof(intmax_t) == 4);
CHECK(limits, LLONG_MAX == 9223372036854775807LL && ULLONG_MAX == 0xffffffffffffffffULL);
CHECK(decimal, SAME(32768, long) && SAME(2147483648, long long));
CHECK(hexadecimal, SAME(0xffff, unsigned int) && SAME(0xffffffff, unsigned long));
CHECK(suffixes, SAME(1LL, long long) && SAME(1uLL, unsigned long long) &&
      SAME(0xffffffffLL, long long) && SAME(0x8000000000000000LL, unsigned long long) &&
      SAME(4294967296UL, unsigned long long));
CHECK(conversions, SAME(1UL + 1LL, long long) && SAME(1ULL + 1LL, unsigned long long) &&
      SAME(1U + 1L, long));
CHECK(division, ULLONG_MAX / 3 == 6148914691236517205ULL && ULLONG_MAX % 3 == 0);
CHECK(comparison, ULLONG_MAX > 1 && !(ULLONG_MAX < 1) && !(-1LL < 1ULL));
CHECK(shifts, (ULLONG_MAX >> 63) == 1 && ((-2LL >> 1) == -1));
CHECK(wrap, ULLONG_MAX + 1 == 0 && (1ULL << 63) == 0x8000000000000000ULL);
unsigned long long value = 0x123456789abcdef0ULL;
int __place_5000__anchors[4];
int __place_9000__high;
struct S { int head; int array[2]; } __place_6000__object;
long long __place_5010__address = (long long)&__place_5000__anchors[2];
long long __place_5014__signed = (long long)(short)&__place_9000__high;
unsigned long long __place_5018__unsigned = (unsigned long long)(unsigned long)(short)&__place_9000__high;
unsigned long long __place_501C__plus = (unsigned long long)&__place_5000__anchors + 0x10000ULL;
static void fn(void) {}
unsigned long long __place_5020__function = (unsigned long long)&fn;
unsigned long long __place_5024__member = (unsigned long long)__place_6000__object.array;
long long __place_5028__indirect = (long long)&*(&__place_5000__anchors[2]);
long long __place_502C__choice = 1 ? (long long)&__place_5000__anchors[1] : (long long)&__place_9000__high;
unsigned long long __place_5030__narrow = (unsigned long long)(unsigned short)((long long)&__place_9000__high + 0x8000ULL);
long long __place_5034__minus = (long long)(short)&__place_9000__high - 1LL;
int main(void) { return 0; }
EOF
)

case "$asm" in
  *'0xDEF0,
0x9ABC,
0x5678,
0x1234'*) ;;
  *) echo "incorrect 64-bit initializer serialization" >&2; exit 1 ;;
esac

expect_words() {
  expected=$(printf '.PLACE 0x%s [\n%s,\n%s,\n%s,\n%s\n]' "$@")
  case "$asm" in
    *"$expected"*) ;;
    *) echo "incorrect address initializer at 0x$1" >&2; exit 1 ;;
  esac
}
expect_words 5010 0x5002 0x0000 0x0000 0x0000
expect_words 5014 0x9000 0xFFFF 0xFFFF 0xFFFF
expect_words 5018 0x9000 0xFFFF 0x0000 0x0000
expect_words 501C 0x5000 0x0001 0x0000 0x0000
expect_words 5020 .cc_fn 0x0000 0x0000 0x0000
expect_words 5024 0x6001 0x0000 0x0000 0x0000
expect_words 5028 0x5002 0x0000 0x0000 0x0000
expect_words 502C 0x5001 0x0000 0x0000 0x0000
expect_words 5030 0x1000 0x0000 0x0000 0x0000
expect_words 5034 0x8FFF 0xFFFF 0xFFFF 0xFFFF

reject() {
  if result=$(printf '%s\n' "$1" | ./chibicc -x c -o - - 2>&1); then
    echo "unexpectedly accepted: $1" >&2
    exit 1
  fi
  printf '%s\n' "$result" | grep -q "$2"
}
reject 'int main(void) { return 18446744073709551616ULL; }' 'exceeds 64 bits'
reject 'int main(void) { return 9223372036854775808LL; }' 'signed 64-bit range'
reject 'struct S { unsigned long long x:17; }; int main(void) { return 0; }' 'bitfields must fit'
reject 'long long x = (-9223372036854775807LL - 1) / -1; int main(void) {return 0;}' 'division overflow'
reject 'int x[1] = {[4294967296LL] = 1}; int main(void) {return 0;}' 'array designator'
reject 'struct S { int x:4294967297LL; }; int main(void) {return 0;}' 'bitfields must fit'
reject 'enum E { X = 0xffffffffffffffffULL }; int main(void) {return 0;}' 'enumerator is outside'
reject 'void f(void) {} long long p = (long long)&f + 0; int main(void) {return 0;}' 'unsupported wide code address initializer'
echo 'frontend 64-bit checks passed'
