#ifndef __STDIO_H
#define __STDIO_H

#include <stdarg.h>
#include <virt16.h>

static int printf(const char *format, ...) {
    va_list ap;
    unsigned long count = 0;
    va_start(ap, format);

    while (*format) {
        int width = 0;
        int precision = -1;
        int zero = 0;
        int is_long = 0;
        int negative = 0;
        int length = 0;
        char digits[32];
        const char *text = digits;

        if (*format != '%') {
            virt16_putchar(*format++);
            ++count;
            continue;
        }
        ++format;
        if (*format == '0') {
            zero = 1;
            ++format;
        }
        while (*format >= '0' && *format <= '9') {
            int digit = *format++ - '0';
            if (width > 3276 || (width == 3276 && digit > 7)) {
                va_end(ap);
                return -1;
            }
            width = width * 10 + digit;
        }
        if (*format == '.') {
            precision = 0;
            ++format;
            while (*format >= '0' && *format <= '9') {
                int digit = *format++ - '0';
                if (precision > 3276 || (precision == 3276 && digit > 7)) {
                    va_end(ap);
                    return -1;
                }
                precision = precision * 10 + digit;
            }
        }
        if (*format == 'l') {
            is_long = 1;
            ++format;
        }

        int spec = *format;
        if (spec == 'd' || spec == 'i' || spec == 'u' ||
            spec == 'x' || spec == 'X' || spec == 'o') {
            unsigned long value;
            int base = spec == 'o' ? 8 : (spec == 'x' || spec == 'X' ? 16 : 10);
            if (precision >= 0) {
                va_end(ap);
                return -1;
            }
            if (spec == 'd' || spec == 'i') {
                if (is_long) {
                    long n = va_arg(ap, long);
                    negative = n < 0;
                    value = negative ? 0UL - (unsigned long)n : (unsigned long)n;
                } else {
                    int n = va_arg(ap, int);
                    unsigned int magnitude = n;
                    negative = n < 0;
                    if (negative)
                        magnitude = 0U - magnitude;
                    value = magnitude;
                }
            } else {
                value = is_long ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            }
            do {
                int digit = value % base;
                digits[length++] = digit < 10 ? '0' + digit :
                                   (spec == 'X' ? 'A' : 'a') + digit - 10;
                value /= base;
            } while (value);
            int padding = width - length - negative;
            if (!zero)
                while (padding-- > 0) { virt16_putchar(' '); ++count; }
            if (negative) { virt16_putchar('-'); ++count; }
            if (zero)
                while (padding-- > 0) { virt16_putchar('0'); ++count; }
            while (length > 0) { virt16_putchar(digits[--length]); ++count; }
        } else if ((spec == 's' || spec == 'c' || spec == '%') && !is_long &&
                   (precision < 0 || spec == 's')) {
            if (spec == 's') {
                text = va_arg(ap, const char *);
                if (!text)
                    text = "(null)";
                while ((precision < 0 || length < precision) && text[length]) {
                    if (length == 32767) {
                        va_end(ap);
                        return -1;
                    }
                    ++length;
                }
            } else {
                digits[0] = spec == 'c' ? va_arg(ap, int) : '%';
                length = 1;
            }
            int padding = width - length;
            while (padding-- > 0) { virt16_putchar(' '); ++count; }
            for (int i = 0; i < length; ++i) { virt16_putchar(text[i]); ++count; }
        } else {
            va_end(ap);
            return -1;
        }
        ++format;
    }

    va_end(ap);
    return count > 32767UL ? -1 : (int)count;
}

#endif
