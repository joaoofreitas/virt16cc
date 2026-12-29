#define VIRT16_GRAPHICS_BASE (0x4000 + 0x100)
#define VIRT16_CONSOLE_BASE (VIRT16_GRAPHICS_BASE + 1024)
#define VIRT16_FONT_BASE (VIRT16_CONSOLE_BASE + 256)
#define VIRT16_STACK_TOP 0xe000
#define VIRT16_UART_TX_ADDR 0xfe20
#define VIRT16_TIME_ADDR 0xfe21
#define VIRT16_TPER_ADDR 0xfe22
#define VIRT16_TVEC_ADDR 0xfe23
#define VIRT16_IVEC_ADDR 0xfe24
#define VIRT16_IN_DATA_ADDR 0xfe25
#define VIRT16_IN_STATUS_ADDR 0xfe26
#define VIRT16_UART_STATUS_ADDR 0xfe27
#include <virt16.h>

int allocation[512] = {42};

int main(void)
{
    if (VIRT16_DISP != 0x4100 || VIRT16_CON != 0x4500 || VIRT16_FONT != 0x4600)
        return 1;
    if ((unsigned int)&VIRT16_UART_TX != 0xfe20 || allocation[0] != 42)
        return 2;
    if ((unsigned int)&VIRT16_TIME != 0xfe21 || (unsigned int)&VIRT16_TPER != 0xfe22 ||
        (unsigned int)&VIRT16_TVEC != 0xfe23 || (unsigned int)&VIRT16_IVEC != 0xfe24 ||
        (unsigned int)&VIRT16_IN_DATA != 0xfe25 || (unsigned int)&VIRT16_IN_STATUS != 0xfe26 ||
        (unsigned int)&VIRT16_UART_STATUS != 0xfe27)
        return 4;
    virt16_clear();
    virt16_putchar('A');
    ((int *)VIRT16_DISP)[0] = 0xf000;
    if (((int *)VIRT16_CON)[0] != 'A' || ((int *)VIRT16_FONT)[4] != 0x3078)
        return 3;
    return 0;
}
