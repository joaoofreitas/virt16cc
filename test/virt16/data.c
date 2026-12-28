static char message[] = "virt16";
static char *suffix = message + 4;
static long numbers[] = {70000L, -123456L};
static long *second = numbers + 1;
static struct {
    unsigned low : 3;
    signed middle : 5;
    unsigned high : 8;
} bits = {6, -7, 205};

int main(void) {
    if (sizeof(char) != 1 || sizeof(int) != 1 || sizeof(long) != 2 || sizeof(int *) != 1)
        return __LINE__;
    if (sizeof(message) != 7 || message[0] != 'v' || suffix[1] != '6' || suffix[2])
        return __LINE__;
    if (second - numbers != 1 || *second != -123456L || second[-1] != 70000L)
        return __LINE__;
    if (bits.middle != -7 || bits.high != 205)
        return __LINE__;
    bits.middle = -16;
    if (bits.low != 6 || bits.middle != -16 || bits.high != 205)
        return __LINE__;
    return 0;
}
