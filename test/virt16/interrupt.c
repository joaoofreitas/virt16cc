#include "virt16.h"

static volatile int ticks;
static volatile unsigned key;

VIRT16_ISR void timer(void) {
    asm("LOAD A, #0\nLOAD R15, #0\nCMP A, R15");
    ++ticks;
}

__attribute__((interrupt)) void input(void) {
    key = VIRT16_IN_DATA;
}

int main(void) {
    virt16_set_ivec(input);
    virt16_set_tvec(timer);
    virt16_set_tper(2000);
    virt16_ei();
    while (ticks < 2) {}
    virt16_di();
    if (ticks != 2 || key != 0xabcdU || (VIRT16_IN_STATUS & 1))
        return __LINE__;
    return 0;
}
