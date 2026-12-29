#ifndef __stdio_h
#define __stdio_h

#include <stdarg.h>
#include <stddef.h>
#include <virt16.h>

#define eof (-1)

struct __virt16_format_output {
    char *buffer;
    size_t size;
    unsigned long count;
    int console;
};

static void __virt16_format_putchar(struct __virt16_format_output *out, int c) {
    if (out->console)
        virt16_putchar(c);
    else if (out->size && out->count < out->size - 1)
        out->buffer[(size_t)out->count] = c;
    ++out->count;
}

static int __virt16_vformat(struct __virt16_format_output *out, const char *format, va_list ap) {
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
            __virt16_format_putchar(out, *format++);
            continue;
        }
        ++format;
        if (*format == '0') {
            zero = 1;
            ++format;
        }
        while (*format >= '0' && *format <= '9') {
            int digit = *format++ - '0';
            if (width > 3276 || (width == 3276 && digit > 7))
                return -1;
            width = width * 10 + digit;
        }
        if (*format == '.') {
            precision = 0;
            ++format;
            while (*format >= '0' && *format <= '9') {
                int digit = *format++ - '0';
                if (precision > 3276 || (precision == 3276 && digit > 7))
                    return -1;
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
            if (precision >= 0)
                return -1;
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
                while (padding-- > 0) __virt16_format_putchar(out, ' ');
            if (negative) __virt16_format_putchar(out, '-');
            if (zero)
                while (padding-- > 0) __virt16_format_putchar(out, '0');
            while (length > 0) __virt16_format_putchar(out, digits[--length]);
        } else if ((spec == 's' || spec == 'c' || spec == '%') && !is_long &&
                   (precision < 0 || spec == 's')) {
            if (spec == 's') {
                text = va_arg(ap, const char *);
                if (!text)
                    text = "(null)";
                while ((precision < 0 || length < precision) && text[length]) {
                    if (length == 32767)
                        return -1;
                    ++length;
                }
            } else {
                digits[0] = spec == 'c' ? va_arg(ap, int) : '%';
                length = 1;
            }
            int padding = width - length;
            while (padding-- > 0) __virt16_format_putchar(out, ' ');
            for (int i = 0; i < length; ++i) __virt16_format_putchar(out, text[i]);
        } else {
            return -1;
        }
        ++format;
    }

    return out->count > 32767UL ? -1 : (int)out->count;
}

static int printf(const char *format, ...) {
    struct __virt16_format_output out = {NULL, 0, 0, 1};
    va_list ap;
    va_start(ap, format);
    int result = __virt16_vformat(&out, format, ap);
    va_end(ap);
    return result;
}

static int snprintf(char *buffer, size_t size, const char *format, ...) {
    struct __virt16_format_output out = {buffer, size, 0, 0};
    va_list ap;
    va_start(ap, format);
    int result = __virt16_vformat(&out, format, ap);
    va_end(ap);
    if (size)
        buffer[out.count < size ? (size_t)out.count : size - 1] = 0;
    return result;
}

#endif
