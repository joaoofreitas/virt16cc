#ifndef __STDLIB_H
#define __STDLIB_H

#include <errno.h>
#include <limits.h>
#include <stddef.h>

#ifndef VIRT16_HEAP_WORDS
#define VIRT16_HEAP_WORDS 2048
#endif

#if VIRT16_HEAP_WORDS < 2 || VIRT16_HEAP_WORDS > 32767
#error VIRT16_HEAP_WORDS must be between 2 and 32767
#endif

static unsigned int __virt16_heap[VIRT16_HEAP_WORDS];
static int __virt16_heap_initialized = 0;

static void* malloc(size_t size)
{
    if (size == 0 || size > VIRT16_HEAP_WORDS - 1)
        return NULL;
    if (!__virt16_heap_initialized)
    {
        __virt16_heap[0] = VIRT16_HEAP_WORDS - 1;
        __virt16_heap_initialized = 1;
    }
    size_t pos = 0;
    while (pos < VIRT16_HEAP_WORDS)
    {
        unsigned int header = __virt16_heap[pos];
        size_t available = header & 0x7fffU;
        if (!(header & 0x8000U) && available >= size)
        {
            if (available - size >= 2)
            {
                __virt16_heap[pos + size + 1] = available - size - 1;
                available = size;
            }
            __virt16_heap[pos] = available | 0x8000U;
            return &__virt16_heap[pos + 1];
        }
        pos += available + 1;
    }
    return NULL;
}

static void free(void* ptr)
{
    if (!ptr || !__virt16_heap_initialized)
        return;
    size_t pos = 0;
    size_t previous = VIRT16_HEAP_WORDS;
    while (pos < VIRT16_HEAP_WORDS)
    {
        size_t block = __virt16_heap[pos] & 0x7fffU;
        if (ptr == (void*)&__virt16_heap[pos + 1])
        {
            if (!(__virt16_heap[pos] & 0x8000U))
                return;
            __virt16_heap[pos] = block;
            if (previous < VIRT16_HEAP_WORDS && !(__virt16_heap[previous] & 0x8000U))
            {
                __virt16_heap[previous] += block + 1;
                pos = previous;
            }
            size_t next = pos + __virt16_heap[pos] + 1;
            if (next < VIRT16_HEAP_WORDS && !(__virt16_heap[next] & 0x8000U))
                __virt16_heap[pos] += __virt16_heap[next] + 1;
            return;
        }
        previous = pos;
        pos += block + 1;
    }
}

static void* calloc(size_t count, size_t size)
{
    if (size && count > (size_t)-1 / size)
        return NULL;
    size_t total = count * size;
    unsigned char* ptr = malloc(total);
    if (ptr)
        for (size_t i = 0; i < total; ++i)
            ptr[i] = 0;
    return ptr;
}

static void* realloc(void* ptr, size_t size)
{
    if (!ptr)
        return malloc(size);
    if (!size)
    {
        free(ptr);
        return NULL;
    }
    size_t pos = 0;
    while (__virt16_heap_initialized && pos < VIRT16_HEAP_WORDS)
    {
        size_t block = __virt16_heap[pos] & 0x7fffU;
        if (ptr == (void*)&__virt16_heap[pos + 1] && (__virt16_heap[pos] & 0x8000U))
        {
            if (size <= block)
                return ptr;
            unsigned char* result = malloc(size);
            if (!result)
                return NULL;
            for (size_t i = 0; i < block; ++i)
                result[i] = ((unsigned char*)ptr)[i];
            free(ptr);
            return result;
        }
        pos += block + 1;
    }
    return NULL;
}

static int __virt16_digit(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    return -1;
}

static unsigned long
__virt16_parse_integer(const char* input, char** end, int base, int is_signed, int* negative, int* overflow)
{
    const char* p = input;
    *negative = 0;
    *overflow = 0;
    if (base != 0 && (base < 2 || base > 36))
    {
        errno = EINVAL;
        if (end)
            *end = (char*)input;
        return 0;
    }
    while (*p == ' ' || (*p >= '\t' && *p <= '\r'))
        ++p;
    if (*p == '-' || *p == '+')
        *negative = *p++ == '-';
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && __virt16_digit(p[2]) >= 0 &&
        __virt16_digit(p[2]) < 16)
    {
        base = 16;
        p += 2;
    }
    else if (base == 0)
    {
        base = *p == '0' ? 8 : 10;
    }

    unsigned long limit = is_signed ? (*negative ? 2147483648UL : 2147483647UL) : ULONG_MAX;
    unsigned long cutoff = limit / (unsigned int)base;
    unsigned int last = limit % (unsigned int)base;
    unsigned long value = 0;
    const char* digits = p;
    int digit;
    while ((digit = __virt16_digit(*p)) >= 0 && digit < base)
    {
        if (value > cutoff || (value == cutoff && (unsigned int)digit > last))
            *overflow = 1;
        else if (!*overflow)
            value = value * (unsigned int)base + (unsigned int)digit;
        ++p;
    }
    if (end)
        *end = (char*)(p == digits ? input : p);
    return value;
}

static long strtol(const char* input, char** end, int base)
{
    int negative, overflow;
    unsigned long value = __virt16_parse_integer(input, end, base, 1, &negative, &overflow);
    if (overflow)
    {
        errno = ERANGE;
        return negative ? LONG_MIN : LONG_MAX;
    }
    if (negative && value == 2147483648UL)
        return LONG_MIN;
    return negative ? -(long)value : (long)value;
}

static unsigned long strtoul(const char* input, char** end, int base)
{
    int negative, overflow;
    unsigned long value = __virt16_parse_integer(input, end, base, 0, &negative, &overflow);
    if (overflow)
    {
        errno = ERANGE;
        return ULONG_MAX;
    }
    return negative ? 0UL - value : value;
}

static int atoi(const char* input)
{
    return (int)strtol(input, NULL, 10);
}

static long atol(const char* input)
{
    return strtol(input, NULL, 10);
}

/// Set the status to R0 and halt the CPU
static void exit(int status)
{
    (void)status;
    asm("HLT");
}

#endif
