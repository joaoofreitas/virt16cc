#ifndef __STRING_H
#define __STRING_H

#include <stddef.h>
#include <stdint.h>

static void *memcpy(void *dest, const void *src, size_t n) {
    unsigned char *d = dest;
    const unsigned char *s = src;
    for (size_t i = 0; i < n; ++i)
        d[i] = s[i];
    return dest;
}

static void *memmove(void *dest, const void *src, size_t n) {
    unsigned char *d = dest;
    const unsigned char *s = src;
    if ((uintptr_t)d < (uintptr_t)s) {
        for (size_t i = 0; i < n; ++i)
            d[i] = s[i];
    } else {
        while (n > 0) {
            --n;
            d[n] = s[n];
        }
    }
    return dest;
}

static void *memset(void *dest, int value, size_t n) {
    unsigned char *d = dest;
    for (size_t i = 0; i < n; ++i)
        d[i] = (unsigned char)value;
    return dest;
}

static int memcmp(const void *left, const void *right, size_t n) {
    const unsigned char *a = left;
    const unsigned char *b = right;
    for (size_t i = 0; i < n; ++i)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

static void *memchr(const void *data, int value, size_t n) {
    const unsigned char *s = data;
    for (size_t i = 0; i < n; ++i)
        if (s[i] == (unsigned char)value)
            return (void *)(s + i);
    return NULL;
}

static size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n])
        ++n;
    return n;
}

static int strcmp(const char *left, const char *right) {
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b ? 0 : (*a < *b ? -1 : 1);
}

static int strncmp(const char *left, const char *right, size_t n) {
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
        if (!a[i])
            return 0;
    }
    return 0;
}

static char *strcpy(char *dest, const char *src) {
    char *result = dest;
    while ((*dest++ = *src++)) {}
    return result;
}

static char *strncpy(char *dest, const char *src, size_t n) {
    size_t i = 0;
    while (i < n && src[i]) {
        dest[i] = src[i];
        ++i;
    }
    while (i < n)
        dest[i++] = 0;
    return dest;
}

static char *strcat(char *dest, const char *src) {
    strcpy(dest + strlen(dest), src);
    return dest;
}

static char *strncat(char *dest, const char *src, size_t n) {
    char *end = dest + strlen(dest);
    size_t i = 0;
    while (i < n && src[i]) {
        end[i] = src[i];
        ++i;
    }
    end[i] = 0;
    return dest;
}

static char *strchr(const char *s, int value) {
    char c = (char)value;
    for (;;) {
        if (*s == c)
            return (char *)s;
        if (!*s++)
            return NULL;
    }
}

static char *strrchr(const char *s, int value) {
    const char *last = NULL;
    char c = (char)value;
    do {
        if (*s == c)
            last = s;
    } while (*s++);
    return (char *)last;
}

static char *strstr(const char *haystack, const char *needle) {
    if (!*needle)
        return (char *)haystack;
    for (; *haystack; ++haystack) {
        size_t i = 0;
        while (needle[i] && haystack[i] && needle[i] == haystack[i])
            ++i;
        if (!needle[i])
            return (char *)haystack;
    }
    return NULL;
}

#endif
