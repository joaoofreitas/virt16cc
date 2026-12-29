#define VIRT16_FONT_BASE 0x3600
#define VIRT16_NO_DEFAULT_FONT
#include <virt16.h>

int __place_3600__custom_font[384] = {[4] = 0x1234};

int main(void)
{
    return VIRT16_FONT != 0x3600 || ((int *)VIRT16_FONT)[4] != 0x1234;
}
