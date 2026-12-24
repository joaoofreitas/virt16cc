#ifndef __STDINT_H
#define __STDINT_H

#include <limits.h>

// No exact 8-bit or 64-bit types on this word-addressed target.
typedef int int16_t;
typedef unsigned int uint16_t;
typedef long int32_t;
typedef unsigned long uint32_t;
typedef int int_least8_t;
typedef unsigned int uint_least8_t;
typedef int int_least16_t;
typedef unsigned int uint_least16_t;
typedef long int_least32_t;
typedef unsigned long uint_least32_t;
typedef int int_fast8_t;
typedef unsigned int uint_fast8_t;
typedef int int_fast16_t;
typedef unsigned int uint_fast16_t;
typedef long int_fast32_t;
typedef unsigned long uint_fast32_t;
typedef int intptr_t;
typedef unsigned int uintptr_t;
typedef long intmax_t;
typedef unsigned long uintmax_t;

#define INT16_MIN INT_MIN
#define INT16_MAX INT_MAX
#define UINT16_MAX UINT_MAX
#define INT32_MIN LONG_MIN
#define INT32_MAX LONG_MAX
#define UINT32_MAX ULONG_MAX
#define INT_LEAST8_MIN INT_MIN
#define INT_LEAST8_MAX INT_MAX
#define UINT_LEAST8_MAX UINT_MAX
#define INT_LEAST16_MIN INT_MIN
#define INT_LEAST16_MAX INT_MAX
#define UINT_LEAST16_MAX UINT_MAX
#define INT_LEAST32_MIN LONG_MIN
#define INT_LEAST32_MAX LONG_MAX
#define UINT_LEAST32_MAX ULONG_MAX
#define INT_FAST8_MIN INT_MIN
#define INT_FAST8_MAX INT_MAX
#define UINT_FAST8_MAX UINT_MAX
#define INT_FAST16_MIN INT_MIN
#define INT_FAST16_MAX INT_MAX
#define UINT_FAST16_MAX UINT_MAX
#define INT_FAST32_MIN LONG_MIN
#define INT_FAST32_MAX LONG_MAX
#define UINT_FAST32_MAX ULONG_MAX
#define INTPTR_MIN INT_MIN
#define INTPTR_MAX INT_MAX
#define UINTPTR_MAX UINT_MAX
#define INTMAX_MIN LONG_MIN
#define INTMAX_MAX LONG_MAX
#define UINTMAX_MAX ULONG_MAX
#define PTRDIFF_MIN INT_MIN
#define PTRDIFF_MAX INT_MAX
#define SIZE_MAX UINT_MAX
#define WCHAR_MIN INT_MIN
#define WCHAR_MAX INT_MAX

#define INT8_C(n) n
#define UINT8_C(n) n##U
#define INT16_C(n) n
#define UINT16_C(n) n##U
#define INT32_C(n) n##L
#define UINT32_C(n) n##UL
#define INTMAX_C(n) n##L
#define UINTMAX_C(n) n##UL

#endif
