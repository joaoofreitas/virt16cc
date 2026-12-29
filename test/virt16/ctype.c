#include <ctype.h>

int main(void) {
    for (int c = -1; c <= 128; ++c) {
        int upper = c >= 'A' && c <= 'Z';
        int lower = c >= 'a' && c <= 'z';
        int digit = c >= '0' && c <= '9';
        int space = c == ' ' || (c >= '\t' && c <= '\r');
        int graph = c >= 33 && c <= 126;
        if (!!isupper(c) != upper || !!islower(c) != lower ||
            !!isalpha(c) != (upper || lower) || !!isdigit(c) != digit ||
            !!isalnum(c) != (upper || lower || digit))
            return 1;
        if (!!isxdigit(c) != (digit || (c >= 'A' && c <= 'F') ||
                             (c >= 'a' && c <= 'f')) ||
            !!isspace(c) != space || !!isblank(c) != (c == ' ' || c == '\t'))
            return 2;
        if (!!iscntrl(c) != ((c >= 0 && c < 32) || c == 127) ||
            !!isprint(c) != (c >= 32 && c <= 126) || !!isgraph(c) != graph ||
            !!ispunct(c) != (graph && !(upper || lower || digit)))
            return 3;
        if (tolower(c) != (upper ? c + 32 : c) ||
            toupper(c) != (lower ? c - 32 : c))
            return 4;
    }
    return 0;
}
