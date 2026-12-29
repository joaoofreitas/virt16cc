#include <string.h>

int main(void) {
    unsigned int source[] = {0x1234, 0xffff, 0x8000, 1};
    unsigned int dest[4];
    if (memcpy(dest, source, sizeof(source)) != dest || memcmp(dest, source, sizeof(source)))
        return 1;
    if (memset(dest, 0xabcd, 4) != dest || dest[0] != 0xabcd || dest[3] != 0xabcd)
        return 2;
    if (memchr(source, 0x8000, 4) != &source[2] || memchr(source, 2, 4))
        return 3;

    char text[20] = "abcdef";
    if (memmove(text + 1, text, 5) != text + 1 || strcmp(text, "aabcde"))
        return 4;
    strcpy(text, "abcdef");
    if (memmove(text, text + 1, 5) != text || strncmp(text, "bcdef", 5))
        return 5;
    if (strlen("virt16") != 6 || strcmp("a", "b") >= 0 ||
        strncmp("abx", "aby", 2) != 0 || strncmp("abx", "aby", 3) >= 0)
        return 6;

    char wide1[] = {0x8000, 0};
    char wide2[] = {0x7fff, 0};
    if (strcmp(wide1, wide2) <= 0 || memcmp(wide1, wide2, 1) <= 0)
        return 7;
    memset(text, 1, sizeof(text));
    if (strncpy(text, "ab", 4) != text || text[2] || text[3] || text[4] != 1)
        return 8;
    strcpy(text, "abc");
    if (strcat(text, "de") != text || strncat(text, "fgh", 2) != text || strcmp(text, "abcdefg"))
        return 9;
    if (strchr(text, 'c') != text + 2 || strchr(text, 0) != text + 7 ||
        strchr(text, 'z') || strrchr("abaca", 'a')[1] != 0 ||
        strstr(text, "cde") != text + 2 || strstr(text, "") != text || strstr(text, "xyz"))
        return 10;
    return 0;
}
