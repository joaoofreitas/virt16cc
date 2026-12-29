// virt16.h - hardware defaults and console I/O helpers.
//
// Define settings as integer constant expressions before including this
// header, and do not redefine them later in the translation unit. For example:
//   #define VIRT16_GRAPHICS_BASE 0x3900
//   #define VIRT16_CONSOLE_BASE  0x3D00
//   #define VIRT16_FONT_BASE     0x3E00
//   #define VIRT16_UART_TX_ADDR  0xFF07
//   #include <virt16.h>
//
// Buffer bases default to the VM's graphics 0x3000 (1024 words), console
// 0x2900 (256 words), and font 0x3100 (384 words).
//
// The default graphics buffer overlaps the default font; relocate them to use both simultaneously.
//
// VIRT16_GLOBALS_BASE defaults to 0x4000, VIRT16_STACK_TOP and VIRT16_IO_PAGE_BASE to 0xFF00.
//
// The stack grows downward and must stay
// below the reserved I/O page. Set IO_PAGE_BASE to 0x10000 for no such page.
//
// The compiler reserves these ranges and MMIO addresses against code and
// ordinary globals, places the built-in font at FONT_BASE, and configures
// DISP, CON and FONT before main when they differ. Explicit __place_ objects
// and runtime changes are the programmer's responsibility.
//
// Define VIRT16_NO_DEFAULT_FONT to supply or load your own 384-word font.
//
// Each VIRT16_*_ADDR below is an overridable MMIO register address. Defaults match the VM;
// Changing an address requires hardware mapped at that address.
// Register values are writable at runtime, e.g. VIRT16_CON = address or
// VIRT16_TPER = period.
//
// Runtime changes cannot be checked for memory overlap.
//
// Define VIRT16_CONSOLE_UART before including this header to mirror console
// output to UART.
//
// VIRT16_HEAP_WORDS controls the heap in <stdlib.h>.

#ifndef VIRT16_H
#define VIRT16_H

#ifndef VIRT16_GLOBALS_BASE
#define VIRT16_GLOBALS_BASE 0x4000
#endif
#ifndef VIRT16_STACK_TOP
#define VIRT16_STACK_TOP 0xFF00
#endif
#ifndef VIRT16_IO_PAGE_BASE
#define VIRT16_IO_PAGE_BASE 0xFF00
#endif
#ifndef VIRT16_GRAPHICS_BASE
#define VIRT16_GRAPHICS_BASE 0x3000
#endif
#ifndef VIRT16_CONSOLE_BASE
#define VIRT16_CONSOLE_BASE 0x2900
#endif
#ifndef VIRT16_FONT_BASE
#define VIRT16_FONT_BASE 0x3100
#endif

// Console dimensions.
#define VIRT16_COLS 16
#define VIRT16_ROWS 16

// 8×8 bitmap font for ASCII 32-127 (96 glyphs × 4 words each = 384 words).
// Two scan-lines are packed per word: high byte = top row, low byte = bottom row.
// The compiler places this at VIRT16_FONT_BASE.
#ifndef VIRT16_NO_DEFAULT_FONT
static int __virt16_default_font[384] = {
    0x0000, 0x0000, 0x0000, 0x0000, // ' ' (32)
    0x3078, 0x7830, 0x3000, 0x3000, // '!' (33)
    0x6c6c, 0x6c00, 0x0000, 0x0000, // '"' (34)
    0x6c6c, 0xfe6c, 0xfe6c, 0x6c00, // '#' (35)
    0x307c, 0xc078, 0x0cf8, 0x3000, // '$' (36)
    0x00c6, 0xcc18, 0x3066, 0xc600, // '%' (37)
    0x386c, 0x3876, 0xdccc, 0x7600, // '&' (38)
    0x6060, 0xc000, 0x0000, 0x0000, // '\'' (39)
    0x1830, 0x6060, 0x6030, 0x1800, // '(' (40)
    0x6030, 0x1818, 0x1830, 0x6000, // ')' (41)
    0x0066, 0x3cff, 0x3c66, 0x0000, // '*' (42)
    0x0030, 0x30fc, 0x3030, 0x0000, // '+' (43)
    0x0000, 0x0000, 0x0030, 0x3060, // ',' (44)
    0x0000, 0x00fc, 0x0000, 0x0000, // '-' (45)
    0x0000, 0x0000, 0x0030, 0x3000, // '.' (46)
    0x060c, 0x1830, 0x60c0, 0x8000, // '/' (47)
    0x7cc6, 0xcede, 0xf6e6, 0x7c00, // '0' (48)
    0x3070, 0x3030, 0x3030, 0xfc00, // '1' (49)
    0x78cc, 0x0c38, 0x60cc, 0xfc00, // '2' (50)
    0x78cc, 0x0c38, 0x0ccc, 0x7800, // '3' (51)
    0x1c3c, 0x6ccc, 0xfe0c, 0x1e00, // '4' (52)
    0xfcc0, 0xf80c, 0x0ccc, 0x7800, // '5' (53)
    0x3860, 0xc0f8, 0xcccc, 0x7800, // '6' (54)
    0xfccc, 0x0c18, 0x3030, 0x3000, // '7' (55)
    0x78cc, 0xcc78, 0xcccc, 0x7800, // '8' (56)
    0x78cc, 0xcc7c, 0x0c18, 0x7000, // '9' (57)
    0x0030, 0x3000, 0x0030, 0x3000, // ':' (58)
    0x0030, 0x3000, 0x3030, 0x6000, // ';' (59)
    0x1830, 0x60c0, 0x6030, 0x1800, // '<' (60)
    0x0000, 0xfc00, 0x00fc, 0x0000, // '=' (61)
    0x6030, 0x180c, 0x1830, 0x6000, // '>' (62)
    0x78cc, 0x0c18, 0x3000, 0x3000, // '?' (63)
    0x7cc6, 0xdede, 0xdec0, 0x7800, // '@' (64)
    0x3078, 0xcccc, 0xfccc, 0xcc00, // 'A' (65)
    0xfc66, 0x667c, 0x6666, 0xfc00, // 'B' (66)
    0x3c66, 0xc0c0, 0xc066, 0x3c00, // 'C' (67)
    0xf86c, 0x6666, 0x666c, 0xf800, // 'D' (68)
    0xfe62, 0x6878, 0x6862, 0xfe00, // 'E' (69)
    0xfe62, 0x6878, 0x6860, 0xf000, // 'F' (70)
    0x3c66, 0xc0c0, 0xce66, 0x3e00, // 'G' (71)
    0xcccc, 0xccfc, 0xcccc, 0xcc00, // 'H' (72)
    0x7830, 0x3030, 0x3030, 0x7800, // 'I' (73)
    0x1e0c, 0x0c0c, 0xcccc, 0x7800, // 'J' (74)
    0xe666, 0x6c78, 0x6c66, 0xe600, // 'K' (75)
    0xf060, 0x6060, 0x6266, 0xfe00, // 'L' (76)
    0xc6ee, 0xfefe, 0xd6c6, 0xc600, // 'M' (77)
    0xc6e6, 0xf6de, 0xcec6, 0xc600, // 'N' (78)
    0x386c, 0xc6c6, 0xc66c, 0x3800, // 'O' (79)
    0xfc66, 0x667c, 0x6060, 0xf000, // 'P' (80)
    0x78cc, 0xcccc, 0xdc78, 0x1c00, // 'Q' (81)
    0xfc66, 0x667c, 0x6c66, 0xe600, // 'R' (82)
    0x78cc, 0xe070, 0x1ccc, 0x7800, // 'S' (83)
    0xfcb4, 0x3030, 0x3030, 0x7800, // 'T' (84)
    0xcccc, 0xcccc, 0xcccc, 0xfc00, // 'U' (85)
    0xcccc, 0xcccc, 0xcc78, 0x3000, // 'V' (86)
    0xc6c6, 0xc6d6, 0xfeee, 0xc600, // 'W' (87)
    0xc6c6, 0x6c38, 0x386c, 0xc600, // 'X' (88)
    0xcccc, 0xcc78, 0x3030, 0x7800, // 'Y' (89)
    0xfec6, 0x8c18, 0x3266, 0xfe00, // 'Z' (90)
    0x7860, 0x6060, 0x6060, 0x7800, // '[' (91)
    0xc060, 0x3018, 0x0c06, 0x0200, // '\\' (92)
    0x7818, 0x1818, 0x1818, 0x7800, // ']' (93)
    0x1038, 0x6cc6, 0x0000, 0x0000, // '^' (94)
    0x0000, 0x0000, 0x0000, 0x00ff, // '_' (95)
    0x3030, 0x1800, 0x0000, 0x0000, // '`' (96)
    0x0000, 0x780c, 0x7ccc, 0x7600, // 'a' (97)
    0xe060, 0x607c, 0x6666, 0xdc00, // 'b' (98)
    0x0000, 0x78cc, 0xc0cc, 0x7800, // 'c' (99)
    0x1c0c, 0x0c7c, 0xcccc, 0x7600, // 'd' (100)
    0x0000, 0x78cc, 0xfcc0, 0x7800, // 'e' (101)
    0x386c, 0x60f0, 0x6060, 0xf000, // 'f' (102)
    0x0000, 0x76cc, 0xcc7c, 0x0cf8, // 'g' (103)
    0xe060, 0x6c76, 0x6666, 0xe600, // 'h' (104)
    0x3000, 0x7030, 0x3030, 0x7800, // 'i' (105)
    0x0c00, 0x0c0c, 0x0ccc, 0xcc78, // 'j' (106)
    0xe060, 0x666c, 0x786c, 0xe600, // 'k' (107)
    0x7030, 0x3030, 0x3030, 0x7800, // 'l' (108)
    0x0000, 0xccfe, 0xfed6, 0xc600, // 'm' (109)
    0x0000, 0xf8cc, 0xcccc, 0xcc00, // 'n' (110)
    0x0000, 0x78cc, 0xcccc, 0x7800, // 'o' (111)
    0x0000, 0xdc66, 0x667c, 0x60f0, // 'p' (112)
    0x0000, 0x76cc, 0xcc7c, 0x0c1e, // 'q' (113)
    0x0000, 0xdc76, 0x6660, 0xf000, // 'r' (114)
    0x0000, 0x7cc0, 0x780c, 0xf800, // 's' (115)
    0x1030, 0x7c30, 0x3034, 0x1800, // 't' (116)
    0x0000, 0xcccc, 0xcccc, 0x7600, // 'u' (117)
    0x0000, 0xcccc, 0xcc78, 0x3000, // 'v' (118)
    0x0000, 0xc6d6, 0xfefe, 0x6c00, // 'w' (119)
    0x0000, 0xc66c, 0x386c, 0xc600, // 'x' (120)
    0x0000, 0xcccc, 0xcc7c, 0x0cf8, // 'y' (121)
    0x0000, 0xfc98, 0x3064, 0xfc00, // 'z' (122)
    0x1c30, 0x30e0, 0x3030, 0x1c00, // '{' (123)
    0x1818, 0x1800, 0x1818, 0x1800, // '|' (124)
    0xe030, 0x301c, 0x3030, 0xe000, // '}' (125)
    0x76dc, 0x0000, 0x0000, 0x0000, // '~' (126)
    0x0000, 0x0000, 0x0000, 0x0000, // DEL (127)
};
#endif

// VM register addresses. Reading IN_DATA acknowledges pending input.
#ifndef VIRT16_DISP_ADDR
#define VIRT16_DISP_ADDR 0xff00 // graphics framebuffer base
#endif
#ifndef VIRT16_TIME_ADDR
#define VIRT16_TIME_ADDR 0xff01 // timer counter
#endif
#ifndef VIRT16_TPER_ADDR
#define VIRT16_TPER_ADDR 0xff02 // timer period; 0 disables it
#endif
#ifndef VIRT16_TVEC_ADDR
#define VIRT16_TVEC_ADDR 0xff03 // timer interrupt handler
#endif
#ifndef VIRT16_IVEC_ADDR
#define VIRT16_IVEC_ADDR 0xff04 // input interrupt handler
#endif
#ifndef VIRT16_IN_DATA_ADDR
#define VIRT16_IN_DATA_ADDR 0xff05 // input value; read acknowledges it
#endif
#ifndef VIRT16_IN_STATUS_ADDR
#define VIRT16_IN_STATUS_ADDR 0xff06 // bit 0: unread input
#endif
#ifndef VIRT16_UART_TX_ADDR
#define VIRT16_UART_TX_ADDR 0xff07 // UART transmit data
#endif
#ifndef VIRT16_UART_STATUS_ADDR
#define VIRT16_UART_STATUS_ADDR 0xff08 // bit 0: transmit ready
#endif
#ifndef VIRT16_CON_ADDR
#define VIRT16_CON_ADDR 0xff09 // console character buffer base
#endif
#ifndef VIRT16_FONT_ADDR
#define VIRT16_FONT_ADDR 0xff0a // console font base
#endif

#define VIRT16_MMIO(addr) (*(volatile unsigned int*)(addr))
#define VIRT16_DISP VIRT16_MMIO(VIRT16_DISP_ADDR)
#define VIRT16_TIME VIRT16_MMIO(VIRT16_TIME_ADDR)
#define VIRT16_TPER VIRT16_MMIO(VIRT16_TPER_ADDR)
#define VIRT16_TVEC VIRT16_MMIO(VIRT16_TVEC_ADDR)
#define VIRT16_IVEC VIRT16_MMIO(VIRT16_IVEC_ADDR)
#define VIRT16_IN_DATA VIRT16_MMIO(VIRT16_IN_DATA_ADDR)
#define VIRT16_IN_STATUS VIRT16_MMIO(VIRT16_IN_STATUS_ADDR)
#define VIRT16_UART_TX VIRT16_MMIO(VIRT16_UART_TX_ADDR)
#define VIRT16_UART_STATUS VIRT16_MMIO(VIRT16_UART_STATUS_ADDR)
#define VIRT16_CON VIRT16_MMIO(VIRT16_CON_ADDR)
#define VIRT16_FONT VIRT16_MMIO(VIRT16_FONT_ADDR)

// Mark handlers with VIRT16_ISR and return normally; the compiler emits RETI.
#define VIRT16_ISR __attribute__((interrupt))
#define virt16_set_tvec(fn) (VIRT16_TVEC = (unsigned int)(fn))
#define virt16_set_ivec(fn) (VIRT16_IVEC = (unsigned int)(fn))
#define virt16_write_tper(n) (VIRT16_TPER = (n))
// TIME triggers on equality, not >=. Restart it before arming a shorter period.
static void virt16_set_tper(unsigned period)
{
    VIRT16_TIME = 0;
    virt16_write_tper(period);
}
#define virt16_ei() asm("EI")
#define virt16_di() asm("DI")

static int _con_col = 0;
static int _con_row = 0;

// Send the low byte when the UART is ready.
static void virt16_uart_putchar(unsigned int c)
{
    while (!(VIRT16_UART_STATUS & 1))
    {
    }
    VIRT16_UART_TX = c;
}

// Clear the console buffer and reset the cursor.
static void virt16_clear()
{
    int* buf = (int*)VIRT16_CON;
    int i;
    for (i = 0; i < VIRT16_COLS * VIRT16_ROWS; i = i + 1)
        buf[i] = 0;
    _con_col = 0;
    _con_row = 0;
}

// Scroll the console up by one row: copy rows 1..ROWS-1 to 0..ROWS-2,
// then clear the last row.
static void virt16_scroll()
{
    int* buf = (int*)VIRT16_CON;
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
static void virt16_putchar(int c)
{
    int* buf = (int*)VIRT16_CON;
#ifdef VIRT16_CONSOLE_UART
    virt16_uart_putchar(c);
#endif
    if (_con_row >= VIRT16_ROWS)
    {
        virt16_scroll();
        _con_row = VIRT16_ROWS - 1;
    }
    if (c == '\n')
    {
        _con_col = 0;
        _con_row = _con_row + 1;
        return;
    }
    buf[_con_row * VIRT16_COLS + _con_col] = c;
    _con_col = _con_col + 1;
    if (_con_col >= VIRT16_COLS)
    {
        _con_col = 0;
        _con_row = _con_row + 1;
    }
}

// Write a null-terminated string to the console.
static void virt16_print(const char* s)
{
    while (*s)
    {
        virt16_putchar(*s);
        s = s + 1;
    }
}

// Write a decimal long (32-bit signed) to the console.
static void virt16_print_long(long n)
{
    char digits[10];
    int i = 0;
    unsigned long mag = n;
    if (n < 0)
    {
        virt16_putchar('-');
        mag = 0UL - mag;
    }
    do
    {
        digits[i++] = '0' + mag % 10UL;
        mag /= 10UL;
    } while (mag);
    while (i > 0)
    {
        i = i - 1;
        virt16_putchar(digits[i]);
    }
}

// Write a decimal integer to the console.
static void virt16_print_int(int n)
{
    char digits[5];
    int i = 0;
    unsigned int mag = n;
    if (n < 0)
    {
        virt16_putchar('-');
        mag = 0U - mag;
    }
    do
    {
        digits[i++] = '0' + mag % 10U;
        mag /= 10U;
    } while (mag);
    while (i > 0)
    {
        i = i - 1;
        virt16_putchar(digits[i]);
    }
}

#endif
