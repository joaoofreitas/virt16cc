set -eu

work=$1
assembler="$PWD/../tools/bin/virt16as"

./chibicc -Iinclude -o "$work/layout-default.asm" test/virt16/layout.c
grep -Fq '.PLACE 0x3100 [' "$work/layout-default.asm"
./chibicc -Iinclude -o "$work/layout-custom.asm" test/virt16/layout_custom.c
grep -Fq '.PLACE 0x4600 [' "$work/layout-custom.asm"
grep -Fq '.PLACE 0x4780 [' "$work/layout-custom.asm"
grep -Fq 'LOAD SP, #0xE000' "$work/layout-custom.asm"
cat >"$work/layout-start.expected" <<'EOF'
.main:
    LOAD SP, #0xE000
    LOAD R0, #0xFF00
    LOAD R1, #0x4100
    STORE R0, R1
    LOAD R0, #0xFF09
    LOAD R1, #0x4500
    STORE R0, R1
    LOAD R0, #0xFF0A
    LOAD R1, #0x4600
    STORE R0, R1
    LOAD R0, #0
    LOAD R1, #0
    CMP R0, R1
    CALL .cc_main
    HLT
EOF
sed -n '1,16p' "$work/layout-custom.asm" >"$work/layout-start.actual"
cmp "$work/layout-start.expected" "$work/layout-start.actual"
"$assembler" "$work/layout-custom.asm" -o "$work/build/layout-custom.bin"

./chibicc -Iinclude -o "$work/layout-font.asm" test/virt16/layout_font.c
grep -Fq '.PLACE 0x3600 [' "$work/layout-font.asm"
if grep -Fq '.PLACE 0x3100 [' "$work/layout-font.asm"; then
    echo "Emitted the built-in font when disabled" >&2
    exit 1
fi
"$assembler" "$work/layout-font.asm" -o "$work/build/layout-font.bin"

cat >"$work/layout-registers.c" <<'EOF'
#define VIRT16_DISP_ADDR 0xfe10
#define VIRT16_CON_ADDR 0xfe11
#define VIRT16_FONT_ADDR 0xfe12
#include <virt16.h>
int main(void) { return 0; }
EOF
./chibicc -Iinclude -o "$work/layout-registers.asm" "$work/layout-registers.c"
grep -Fq 'LOAD R0, #0xFE10' "$work/layout-registers.asm"
grep -Fq 'LOAD R0, #0xFE11' "$work/layout-registers.asm"
grep -Fq 'LOAD R0, #0xFE12' "$work/layout-registers.asm"

cat >"$work/layout-registers.c" <<'EOF'
#define VIRT16_UART_TX_ADDR 0x4001
#include <virt16.h>
int allocation[2] = {42};
int main(void) { return allocation[0] != 42; }
EOF
./chibicc -Iinclude -o "$work/layout-registers.asm" "$work/layout-registers.c"
grep -Fq '.PLACE 0x4002 [' "$work/layout-registers.asm"

cat >"$work/layout-memory.c" <<'EOF'
#define VIRT16_GLOBALS_BASE 0x4800
#define VIRT16_STACK_TOP 0xd000
#include <virt16.h>
int allocation[2] = {42};
int main(void) { return allocation[0] != 42; }
EOF
./chibicc -Iinclude -o "$work/layout-memory.asm" "$work/layout-memory.c"
grep -Fq '.PLACE 0x4800 [' "$work/layout-memory.asm"
grep -Fq 'LOAD SP, #0xD000' "$work/layout-memory.asm"

cat >"$work/layout-memory.c" <<'EOF'
#define VIRT16_IO_PAGE_BASE 0x10000
#define VIRT16_STACK_TOP 0xfffe
#include <virt16.h>
int __place_FF20__placed = 7;
int main(void) { return __place_FF20__placed != 7; }
EOF
./chibicc -Iinclude -o "$work/layout-memory.asm" "$work/layout-memory.c"
grep -Fq '.PLACE 0xFF20 [' "$work/layout-memory.asm"
"$assembler" "$work/layout-memory.asm" -o "$work/build/layout-memory.bin"

cat >"$work/layout-invalid.c" <<'EOF'
#define VIRT16_FONT_BASE missing_address
#include <virt16.h>
int main(void) { return 0; }
EOF
if ./chibicc -Iinclude -o "$work/layout-invalid.asm" "$work/layout-invalid.c" 2>"$work/layout-error"; then
    echo "Accepted an invalid layout expression" >&2
    exit 1
fi
grep -q 'undefined identifier in configuration' "$work/layout-error"

cat >"$work/layout-invalid.c" <<'EOF'
#define VIRT16_CONSOLE_BASE 0xff00
#include <virt16.h>
int main(void) { return 0; }
EOF
if ./chibicc -Iinclude -o "$work/layout-invalid.asm" "$work/layout-invalid.c" 2>"$work/layout-error"; then
    echo "Accepted a video buffer in the I/O page" >&2
    exit 1
fi
grep -q 'video buffer overlaps I/O page' "$work/layout-error"

cat >"$work/layout-invalid.c" <<'EOF'
#define VIRT16_CONSOLE_BASE 0x3800
#define VIRT16_GRAPHICS_BASE 0x3800
#include <virt16.h>
int main(void) { return 0; }
EOF
if ./chibicc -Iinclude -o "$work/layout-invalid.asm" "$work/layout-invalid.c" 2>"$work/layout-error"; then
    echo "Accepted overlapping video buffers" >&2
    exit 1
fi
grep -q 'video buffers overlap' "$work/layout-error"

cat >"$work/layout-invalid.c" <<'EOF'
#define VIRT16_UART_TX_ADDR 0x10000
#include <virt16.h>
int main(void) { return 0; }
EOF
if ./chibicc -Iinclude -o "$work/layout-invalid.asm" "$work/layout-invalid.c" 2>"$work/layout-error"; then
    echo "Accepted an invalid peripheral address" >&2
    exit 1
fi
grep -q 'invalid VIRT16_UART_TX_ADDR' "$work/layout-error"

cat >"$work/layout-invalid.c" <<'EOF'
#define VIRT16_UART_TX_ADDR 0x3000
#include <virt16.h>
int main(void) { return 0; }
EOF
if ./chibicc -Iinclude -o "$work/layout-invalid.asm" "$work/layout-invalid.c" 2>"$work/layout-error"; then
    echo "Accepted a peripheral inside a video buffer" >&2
    exit 1
fi
grep -q 'overlaps a video buffer' "$work/layout-error"

awk 'BEGIN {
    print "#define VIRT16_UART_TX_ADDR 0x0100"
    print "int main(void) {"
    for (i=0; i<200; i++) print "asm(\"NOP\");"
    print "return 0; }"
}' >"$work/layout-invalid.c"
if ./chibicc -o "$work/layout-invalid.asm" "$work/layout-invalid.c" 2>"$work/layout-error"; then
    echo "Accepted code overlapping a peripheral register" >&2
    exit 1
fi
grep -q 'code overlaps reserved memory' "$work/layout-error"

cat >"$work/layout-invalid.c" <<'EOF'
#define VIRT16_STACK_TOP 0xff01
#include <virt16.h>
int main(void) { return 0; }
EOF
if ./chibicc -Iinclude -o "$work/layout-invalid.asm" "$work/layout-invalid.c" 2>"$work/layout-error"; then
    echo "Accepted a stack in the I/O page" >&2
    exit 1
fi
grep -q 'invalid globals or stack layout' "$work/layout-error"

cat >"$work/layout-invalid.c" <<'EOF'
#define VIRT16_IO_PAGE_BASE 0x8000
#define VIRT16_STACK_TOP 0x8000
#include <virt16.h>
int __place_8001__placed = 7;
int main(void) { return 0; }
EOF
if ./chibicc -Iinclude -o "$work/layout-invalid.asm" "$work/layout-invalid.c" 2>"$work/layout-error"; then
    echo "Accepted initialized data in the configured I/O page" >&2
    exit 1
fi
grep -q 'overlaps I/O page' "$work/layout-error"

awk 'BEGIN { print "int main(void) {"; for (i=0; i<5500; i++) print "asm(\"NOP\");"; print "return 0; }" }' >"$work/layout-big.c"
if ./chibicc -o "$work/layout-big.asm" "$work/layout-big.c" 2>"$work/layout-error"; then
    echo "Default layout accepted oversized code" >&2
    exit 1
fi
grep -q 'code overlaps reserved memory' "$work/layout-error"
./chibicc -DVIRT16_GRAPHICS_BASE=0x3900 -DVIRT16_CONSOLE_BASE=0x3d00 \
    -DVIRT16_FONT_BASE=0x3e00 -o "$work/layout-big.asm" "$work/layout-big.c"

awk 'BEGIN { print "int main(void) {"; for (i=0; i<7400; i++) print "asm(\"NOP\");"; print "return 0; }" }' >"$work/layout-big.c"
if ./chibicc -DVIRT16_GRAPHICS_BASE=0x3900 -DVIRT16_CONSOLE_BASE=0x3d00 \
    -DVIRT16_FONT_BASE=0x3e00 -o "$work/layout-big.asm" "$work/layout-big.c" 2>"$work/layout-error"; then
    echo "Custom layout accepted oversized code" >&2
    exit 1
fi
grep -q 'code overlaps reserved memory' "$work/layout-error"

awk 'BEGIN {
    print "#define VIRT16_GRAPHICS_BASE 0x4100"
    print "#define VIRT16_CONSOLE_BASE 0x4500"
    print "#define VIRT16_FONT_BASE 0x4600"
    print "int main(void) {"
    for (i=0; i<7400; i++) print "asm(\"NOP\");"
    print "return 0; }"
}' >"$work/layout-big.c"
./chibicc -o "$work/layout-big.asm" "$work/layout-big.c"
"$assembler" "$work/layout-big.asm" -o "$work/build/layout-big.bin"

awk 'BEGIN {
    print "#define VIRT16_GRAPHICS_BASE 0x4100"
    print "#define VIRT16_CONSOLE_BASE 0x4500"
    print "#define VIRT16_FONT_BASE 0x4600"
    print "int main(void) {"
    for (i=0; i<8200; i++) print "asm(\"NOP\");"
    print "return 0; }"
}' >"$work/layout-big.c"
if ./chibicc -o "$work/layout-big.asm" "$work/layout-big.c" 2>"$work/layout-error"; then
    echo "Custom layout accepted code overlapping globals" >&2
    exit 1
fi
grep -q 'code overlaps reserved memory' "$work/layout-error"

echo 'int __place_0000__x = 1; int main(void) {}' >"$work/layout-overlap.c"
if ./chibicc -o "$work/layout-overlap.asm" "$work/layout-overlap.c" 2>"$work/layout-error"; then
    echo "Accepted a placement overlapping code" >&2
    exit 1
fi
grep -q 'overlaps code' "$work/layout-error"
