#ifndef __STDARG_H
#define __STDARG_H

// __va_area__ points to the first unnamed argument. No padding between words.
typedef char *va_list;
#define va_start(ap, last) ((void)((ap) = __va_area__))
#define va_arg(ap, ty) (*(ty *)(((ap) += sizeof(ty)) - sizeof(ty)))
#define va_copy(dest, src) ((void)((dest) = (src)))
#define va_end(ap) ((void)0)

#endif
