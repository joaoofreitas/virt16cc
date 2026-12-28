#include <virt16.h>

int main(void)
{
    if (VIRT16_UART_STATUS != 1)
        return 1;
    VIRT16_UART_STATUS = 0;
    if (VIRT16_UART_STATUS != 1)
        return 2;

    virt16_clear();
    virt16_putchar('Q');
    if (*(unsigned int *)0x2900 != 'Q')
        return 3;

    virt16_clear();
    virt16_print("Hello\n");
    virt16_clear();
    for (int i = 0; i < 17; ++i)
        virt16_print("x\n");
    virt16_putchar('z');

    virt16_uart_putchar(0x141);
    VIRT16_UART_TX = 0x100;
    return 0;
}
