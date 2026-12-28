#define VIRT16_CONSOLE_UART
#include <virt16.h>
#include <stdio.h>

int main(void)
{
    virt16_clear();
    virt16_print("Hi\n");
    virt16_print_int(42);
    if (*(unsigned int *)0x2900 != 'H' || *(unsigned int *)0x2901 != 'i' ||
        *(unsigned int *)0x2910 != '4' || *(unsigned int *)0x2911 != '2')
        return 1;
    if (printf(" %04x", 42U) != 5 ||
        *(unsigned int *)0x2912 != ' ' || *(unsigned int *)0x2916 != 'a')
        return 2;
    return 0;
}
