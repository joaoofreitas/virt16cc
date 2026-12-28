// virt16.h — Virt16 VM hardware definitions and console I/O helpers
//
// Memory map:
//   0x2900–0x29FF  Default console buffer (16×16 = 256 words, one ASCII code per cell)
//   0x3100–0x327F  Default font glyph data (4 words per glyph, ASCII 32–127)
//
// Usage: #include "virt16.h" — that's it. The font is a static global placed
// at 0x3100 automatically. To use a different font, point VIRT16_FONT at it.
// To move the console, point VIRT16_CON at a 256-word buffer; the print
// functions follow it.

#ifndef VIRT16_H
#define VIRT16_H

// Console dimensions.
#define VIRT16_COLS 16
#define VIRT16_ROWS 16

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

// virt16b I/O page. Reading IN_DATA acknowledges the pending input.
#define VIRT16_MMIO(addr) (*(volatile unsigned int *)(addr))
#define VIRT16_DISP      VIRT16_MMIO(0xff00)
#define VIRT16_TIME      VIRT16_MMIO(0xff01)
#define VIRT16_TPER      VIRT16_MMIO(0xff02)
#define VIRT16_TVEC      VIRT16_MMIO(0xff03)
#define VIRT16_IVEC      VIRT16_MMIO(0xff04)
#define VIRT16_IN_DATA   VIRT16_MMIO(0xff05)
#define VIRT16_IN_STATUS VIRT16_MMIO(0xff06)
#define VIRT16_UART_TX   VIRT16_MMIO(0xff07)
#define VIRT16_UART_STATUS VIRT16_MMIO(0xff08)
#define VIRT16_CON       VIRT16_MMIO(0xff09)
#define VIRT16_FONT      VIRT16_MMIO(0xff0a)

// Mark handlers with VIRT16_ISR and return normally; the compiler emits RETI.
#define VIRT16_ISR __attribute__((interrupt))
#define virt16_set_tvec(fn) (VIRT16_TVEC = (unsigned int)(fn))
#define virt16_set_ivec(fn) (VIRT16_IVEC = (unsigned int)(fn))
#define virt16_write_tper(n) (VIRT16_TPER = (n))
// TIME triggers on equality, not >=. Restart it before arming a shorter period.
static void virt16_set_tper(unsigned period) {
    VIRT16_TIME = 0;
    virt16_write_tper(period);
}
#define virt16_ei()  asm("EI")
#define virt16_di()  asm("DI")

static int _con_col = 0;
static int _con_row = 0;

// Send the low byte when the UART is ready.
static void virt16_uart_putchar(unsigned int c) {
    while (!(VIRT16_UART_STATUS & 1)) {}
    VIRT16_UART_TX = c;
}

// Clear the console buffer and reset the cursor.
static void virt16_clear() {
    int *buf = (int *)VIRT16_CON;
    int i;
    for (i = 0; i < VIRT16_COLS * VIRT16_ROWS; i = i + 1)
        buf[i] = 0;
    _con_col = 0;
    _con_row = 0;
}

// Scroll the console up by one row: copy rows 1..ROWS-1 to 0..ROWS-2,
// then clear the last row.
static void virt16_scroll() {
    int *buf = (int *)VIRT16_CON;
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
    int *buf = (int *)VIRT16_CON;
#ifdef VIRT16_CONSOLE_UART
    virt16_uart_putchar(c);
#endif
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
static void virt16_print(const char *s) {
    while (*s) {
        virt16_putchar(*s);
        s = s + 1;
    }
}

// Write a decimal long (32-bit signed) to the console.
static void virt16_print_long(long n) {
    char digits[10];
    int i = 0;
    unsigned long mag = n;
    if (n < 0) {
        virt16_putchar('-');
        mag = 0UL - mag;
    }
    do {
        digits[i++] = '0' + mag % 10UL;
        mag /= 10UL;
    } while (mag);
    while (i > 0) {
        i = i - 1;
        virt16_putchar(digits[i]);
    }
}

// Write a decimal integer to the console.
static void virt16_print_int(int n) {
    char digits[5];
    int i = 0;
    unsigned int mag = n;
    if (n < 0) {
        virt16_putchar('-');
        mag = 0U - mag;
    }
    do {
        digits[i++] = '0' + mag % 10U;
        mag /= 10U;
    } while (mag);
    while (i > 0) {
        i = i - 1;
        virt16_putchar(digits[i]);
    }
}

#endif
