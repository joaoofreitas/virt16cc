// virt16.h — Virt16 VM hardware definitions and console I/O helpers
//
// Memory map:
//   0x2900–0x29FF  Console character buffer (16×16 = 256 words, one ASCII code per cell)
//   0x3100–0x327F  Font glyph data (4 words per glyph, ASCII 32–127)
//
// Usage: #include "virt16.h" — that's it. The font is a static global placed
// at 0x3100 automatically. To use a different font, overwrite memory starting
// at 0x3100 before calling any print functions.

#ifndef VIRT16_H
#define VIRT16_H

// Console dimensions.
#define VIRT16_COLS 16
#define VIRT16_ROWS 16
#define VIRT16_CON_ADDR 0x2900

// 8×8 bitmap font for ASCII 32-127 (96 glyphs × 4 words each = 384 words).
// Two scan-lines are packed per word: high byte = top row, low byte = bottom row.
// Placed at 0x3100 by the __place_ naming convention (see codegen.c).
static int __place_3100__font[384] = {
    0x0000, 0x0000, 0x0000, 0x0000,  // ' ' (32)
    0x3078, 0x7830, 0x3000, 0x3000,  // '!' (33)
    0x6c6c, 0x6c00, 0x0000, 0x0000,  // '"' (34)
    0x6c6c, 0xfe6c, 0xfe6c, 0x6c00,  // '#' (35)
    0x307c, 0xc078, 0x0cf8, 0x3000,  // '$' (36)
    0x00c6, 0xcc18, 0x3066, 0xc600,  // '%' (37)
    0x386c, 0x3876, 0xdccc, 0x7600,  // '&' (38)
    0x6060, 0xc000, 0x0000, 0x0000,  // '\'' (39)
    0x1830, 0x6060, 0x6030, 0x1800,  // '(' (40)
    0x6030, 0x1818, 0x1830, 0x6000,  // ')' (41)
    0x0066, 0x3cff, 0x3c66, 0x0000,  // '*' (42)
    0x0030, 0x30fc, 0x3030, 0x0000,  // '+' (43)
    0x0000, 0x0000, 0x0030, 0x3060,  // ',' (44)
    0x0000, 0x00fc, 0x0000, 0x0000,  // '-' (45)
    0x0000, 0x0000, 0x0030, 0x3000,  // '.' (46)
    0x060c, 0x1830, 0x60c0, 0x8000,  // '/' (47)
    0x7cc6, 0xcede, 0xf6e6, 0x7c00,  // '0' (48)
    0x3070, 0x3030, 0x3030, 0xfc00,  // '1' (49)
    0x78cc, 0x0c38, 0x60cc, 0xfc00,  // '2' (50)
    0x78cc, 0x0c38, 0x0ccc, 0x7800,  // '3' (51)
    0x1c3c, 0x6ccc, 0xfe0c, 0x1e00,  // '4' (52)
    0xfcc0, 0xf80c, 0x0ccc, 0x7800,  // '5' (53)
    0x3860, 0xc0f8, 0xcccc, 0x7800,  // '6' (54)
    0xfccc, 0x0c18, 0x3030, 0x3000,  // '7' (55)
    0x78cc, 0xcc78, 0xcccc, 0x7800,  // '8' (56)
    0x78cc, 0xcc7c, 0x0c18, 0x7000,  // '9' (57)
    0x0030, 0x3000, 0x0030, 0x3000,  // ':' (58)
    0x0030, 0x3000, 0x3030, 0x6000,  // ';' (59)
    0x1830, 0x60c0, 0x6030, 0x1800,  // '<' (60)
    0x0000, 0xfc00, 0x00fc, 0x0000,  // '=' (61)
    0x6030, 0x180c, 0x1830, 0x6000,  // '>' (62)
    0x78cc, 0x0c18, 0x3000, 0x3000,  // '?' (63)
    0x7cc6, 0xdede, 0xdec0, 0x7800,  // '@' (64)
    0x3078, 0xcccc, 0xfccc, 0xcc00,  // 'A' (65)
    0xfc66, 0x667c, 0x6666, 0xfc00,  // 'B' (66)
    0x3c66, 0xc0c0, 0xc066, 0x3c00,  // 'C' (67)
    0xf86c, 0x6666, 0x666c, 0xf800,  // 'D' (68)
    0xfe62, 0x6878, 0x6862, 0xfe00,  // 'E' (69)
    0xfe62, 0x6878, 0x6860, 0xf000,  // 'F' (70)
    0x3c66, 0xc0c0, 0xce66, 0x3e00,  // 'G' (71)
    0xcccc, 0xccfc, 0xcccc, 0xcc00,  // 'H' (72)
    0x7830, 0x3030, 0x3030, 0x7800,  // 'I' (73)
    0x1e0c, 0x0c0c, 0xcccc, 0x7800,  // 'J' (74)
    0xe666, 0x6c78, 0x6c66, 0xe600,  // 'K' (75)
    0xf060, 0x6060, 0x6266, 0xfe00,  // 'L' (76)
    0xc6ee, 0xfefe, 0xd6c6, 0xc600,  // 'M' (77)
    0xc6e6, 0xf6de, 0xcec6, 0xc600,  // 'N' (78)
    0x386c, 0xc6c6, 0xc66c, 0x3800,  // 'O' (79)
    0xfc66, 0x667c, 0x6060, 0xf000,  // 'P' (80)
    0x78cc, 0xcccc, 0xdc78, 0x1c00,  // 'Q' (81)
    0xfc66, 0x667c, 0x6c66, 0xe600,  // 'R' (82)
    0x78cc, 0xe070, 0x1ccc, 0x7800,  // 'S' (83)
    0xfcb4, 0x3030, 0x3030, 0x7800,  // 'T' (84)
    0xcccc, 0xcccc, 0xcccc, 0xfc00,  // 'U' (85)
    0xcccc, 0xcccc, 0xcc78, 0x3000,  // 'V' (86)
    0xc6c6, 0xc6d6, 0xfeee, 0xc600,  // 'W' (87)
    0xc6c6, 0x6c38, 0x386c, 0xc600,  // 'X' (88)
    0xcccc, 0xcc78, 0x3030, 0x7800,  // 'Y' (89)
    0xfec6, 0x8c18, 0x3266, 0xfe00,  // 'Z' (90)
    0x7860, 0x6060, 0x6060, 0x7800,  // '[' (91)
    0xc060, 0x3018, 0x0c06, 0x0200,  // '\\' (92)
    0x7818, 0x1818, 0x1818, 0x7800,  // ']' (93)
    0x1038, 0x6cc6, 0x0000, 0x0000,  // '^' (94)
    0x0000, 0x0000, 0x0000, 0x00ff,  // '_' (95)
    0x3030, 0x1800, 0x0000, 0x0000,  // '`' (96)
    0x0000, 0x780c, 0x7ccc, 0x7600,  // 'a' (97)
    0xe060, 0x607c, 0x6666, 0xdc00,  // 'b' (98)
    0x0000, 0x78cc, 0xc0cc, 0x7800,  // 'c' (99)
    0x1c0c, 0x0c7c, 0xcccc, 0x7600,  // 'd' (100)
    0x0000, 0x78cc, 0xfcc0, 0x7800,  // 'e' (101)
    0x386c, 0x60f0, 0x6060, 0xf000,  // 'f' (102)
    0x0000, 0x76cc, 0xcc7c, 0x0cf8,  // 'g' (103)
    0xe060, 0x6c76, 0x6666, 0xe600,  // 'h' (104)
    0x3000, 0x7030, 0x3030, 0x7800,  // 'i' (105)
    0x0c00, 0x0c0c, 0x0ccc, 0xcc78,  // 'j' (106)
    0xe060, 0x666c, 0x786c, 0xe600,  // 'k' (107)
    0x7030, 0x3030, 0x3030, 0x7800,  // 'l' (108)
    0x0000, 0xccfe, 0xfed6, 0xc600,  // 'm' (109)
    0x0000, 0xf8cc, 0xcccc, 0xcc00,  // 'n' (110)
    0x0000, 0x78cc, 0xcccc, 0x7800,  // 'o' (111)
    0x0000, 0xdc66, 0x667c, 0x60f0,  // 'p' (112)
    0x0000, 0x76cc, 0xcc7c, 0x0c1e,  // 'q' (113)
    0x0000, 0xdc76, 0x6660, 0xf000,  // 'r' (114)
    0x0000, 0x7cc0, 0x780c, 0xf800,  // 's' (115)
    0x1030, 0x7c30, 0x3034, 0x1800,  // 't' (116)
    0x0000, 0xcccc, 0xcccc, 0x7600,  // 'u' (117)
    0x0000, 0xcccc, 0xcc78, 0x3000,  // 'v' (118)
    0x0000, 0xc6d6, 0xfefe, 0x6c00,  // 'w' (119)
    0x0000, 0xc66c, 0x386c, 0xc600,  // 'x' (120)
    0x0000, 0xcccc, 0xcc7c, 0x0cf8,  // 'y' (121)
    0x0000, 0xfc98, 0x3064, 0xfc00,  // 'z' (122)
    0x1c30, 0x30e0, 0x3030, 0x1c00,  // '{' (123)
    0x1818, 0x1800, 0x1818, 0x1800,  // '|' (124)
    0xe030, 0x301c, 0x3030, 0xe000,  // '}' (125)
    0x76dc, 0x0000, 0x0000, 0x0000,  // '~' (126)
    0x0000, 0x0000, 0x0000, 0x0000,  // DEL (127)
};

// 32-bit integer support
//
// `long` is a 32-bit signed type (2 × 16-bit words, lo word at lower address).
// `unsigned long` is the unsigned variant.
//
// Supported operations: +, -, *, /, %, &, |, ^, ~, <<, >>, ==, !=, <, <=, >, >=
// Casts: (long)int_expr  sign-extends; (int)long_expr  truncates to low 16 bits.
//
// Global long initializers work correctly:  long x = 100000L;
// Large literals in expressions are limited to 16-bit range unless
// stored first in a global or constructed via shifts:
//   long big = (long)0x1234 << 16 | (long)0x5678;
//
// Long arguments use 2 register slots each (lo then hi register):
//   long f(long a, int b, long c)  →  R0=a_lo, R1=a_hi, R2=b, R3=c_lo; c_hi on stack
// Long return value is in R0:R1 (lo:hi).

// Interrupt API
//
// Register a timer ISR and start it:
//   virt16_set_tvec(my_isr);   // point TVEC at function my_isr
//   virt16_set_tper(500);      // fire every 500 cycles (compile-time constant)
//   virt16_ei();               // enable interrupts
//
// The ISR must call virt16_isr_return() instead of return.
// It runs with interrupts disabled (re-enabled by RETI).
// R0-R15 are caller-clobbered, so the ISR may corrupt the main program's
// registers. For safety, keep ISRs short and store results in global memory.

// Point TVEC/KVEC at a C function (fn = bare function name, no quotes).
// Expands to the assembler label .cc_<fn> which is the compiled address.
#define virt16_set_tvec(fn)  asm("LOAD TVEC, #.cc_" #fn)
#define virt16_set_kvec(fn)  asm("LOAD KVEC, #.cc_" #fn)

// Set timer period to a compile-time constant (TPER = 0 disables the timer).
#define virt16_set_tper(n)   asm("LOAD TPER, #" #n)

// Set timer period to a runtime value.
// Works because R0 holds the first argument unchanged through the prologue.
static void virt16_write_tper(int period) { asm("MOV TPER, R0"); }

// Enable / disable interrupts.
#define virt16_ei()  asm("EI")
#define virt16_di()  asm("DI")

// Use at the end of an ISR function body in place of return.
// Tears down the compiler frame and executes RETI.
// The compiler's RET epilogue that follows is unreachable dead code.
#define virt16_isr_return() \
    asm("MOV SP, R12"); \
    asm("POP R12"); \
    asm("RETI")

static int _con_col = 0;
static int _con_row = 0;

// Clear the console buffer and reset the cursor.
static void virt16_clear() {
    int *buf = (int *)VIRT16_CON_ADDR;
    int i;
    for (i = 0; i < VIRT16_COLS * VIRT16_ROWS; i = i + 1)
        buf[i] = 0;
    _con_col = 0;
    _con_row = 0;
}

// Scroll the console up by one row: copy rows 1..ROWS-1 to 0..ROWS-2,
// then clear the last row.
static void virt16_scroll() {
    int *buf = (int *)VIRT16_CON_ADDR;
    int r;
    int c;
    for (r = 0; r < VIRT16_ROWS - 1; r = r + 1)
        for (c = 0; c < VIRT16_COLS; c = c + 1)
            buf[r * VIRT16_COLS + c] = buf[(r + 1) * VIRT16_COLS + c];
    for (c = 0; c < VIRT16_COLS; c = c + 1)
        buf[(VIRT16_ROWS - 1) * VIRT16_COLS + c] = 0;
}

// Write one character to the console at the current cursor position.
// Handles '\n' for newlines. Scrolls when the last row is exceeded.
static void virt16_putchar(int c) {
    int *buf = (int *)VIRT16_CON_ADDR;
    if (_con_row >= VIRT16_ROWS) {
        virt16_scroll();
        _con_row = VIRT16_ROWS - 1;
    }
    if (c == '\n') {
        _con_col = 0;
        _con_row = _con_row + 1;
        return;
    }
    buf[_con_row * VIRT16_COLS + _con_col] = c;
    _con_col = _con_col + 1;
    if (_con_col >= VIRT16_COLS) {
        _con_col = 0;
        _con_row = _con_row + 1;
    }
}

// Write a null-terminated string to the console.
static void virt16_print(char *s) {
    while (*s) {
        virt16_putchar(*s);
        s = s + 1;
    }
}

// Write a decimal long (32-bit signed) to the console.
static void virt16_print_long(long n) {
    char digits[10];
    int i;
    int neg;
    neg = 0;
    if (n == (long)0) {
        virt16_putchar('0');
        return;
    }
    if (n < (long)0) {
        neg = 1;
        n = (long)0 - n;
    }
    i = 0;
    while (n > (long)0) {
        digits[i] = (int)(n % (long)10) + '0';
        n = n / (long)10;
        i = i + 1;
    }
    if (neg)
        virt16_putchar('-');
    while (i > 0) {
        i = i - 1;
        virt16_putchar(digits[i]);
    }
}

// Write a decimal integer to the console.
static void virt16_print_int(int n) {
    char digits[6];
    int i;
    int neg;
    neg = 0;
    if (n == 0) {
        virt16_putchar('0');
        return;
    }
    if (n < 0) {
        neg = 1;
        n = 0 - n;
    }
    i = 0;
    while (n > 0) {
        digits[i] = '0' + n % 10;
        n = n / 10;
        i = i + 1;
    }
    if (neg)
        virt16_putchar('-');
    while (i > 0) {
        i = i - 1;
        virt16_putchar(digits[i]);
    }
}

#endif
