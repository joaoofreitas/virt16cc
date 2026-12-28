#define VIRT16_CONSOLE_UART
#include <virt16.h>

int main(void)
{
    virt16_clear();
    virt16_print("Hi\n");
    virt16_print_int(42);
    if (*(unsigned int *)0x2900 != 'H' || *(unsigned int *)0x2901 != 'i' ||
        *(unsigned int *)0x2910 != '4' || *(unsigned int *)0x2911 != '2')
        return 1;
    return 0;
}
