#include <virt16.h>

int main(void)
{
    if (VIRT16_DISP != 0x3000 || VIRT16_CON != 0x2900 || VIRT16_FONT != 0x3100)
        return 1;
    if (((int *)VIRT16_FONT)[4] != 0x3078)
        return 2;
    virt16_clear();
    virt16_putchar('A');
    ((int *)VIRT16_DISP)[0] = 0xf000;
    if (((int *)VIRT16_CON)[0] != 'A' || ((int *)VIRT16_FONT)[4] != 0x3078)
        return 3;
    return 0;
}
