# chibicc for Virt16b

This is a Virt16b fork of [chibicc](https://github.com/rui314/chibicc) by
Rui Ueyama. It preprocesses and parses one C source file, then emits Virt16
assembly. The Virt16 assembler turns that assembly into a VM ROM.

With this checkout at `virt16/virt16cc`, from the Virt16 root:

```sh
make -C virt16cc
cargo build --manifest-path virt16as/Cargo.toml
cd programs
../virt16cc/chibicc c_test.c -o c_test_gen.asm
../tools/bin/virt16as c_test_gen.asm
```

Load `programs/build/c_test_gen.bin` in the VM. Run `make test` from the
compiler directory to test the compiler and examples on the headless VM.

The compiler defaults to `-mvirt16b`; pass `-mvirt16b-m` to use the math
extension. This emits hardware operations for 16-bit multiplication, division
and remainder, and 32-bit multiplication; 32-bit division remains in software.
Recompile existing programs with the option to use the extension.

This fork targets a freestanding, word-addressed machine. `char`, `short`,
`int` and pointers are 16 bits; `long` and `long long` are 32 bits.
Use `#include <virt16.h>` for console and memory-mapped I/O. Build one
translation unit with `main`; there is no linker, full libc, floating-point or
atomic support. See [LICENSE](LICENSE) for the upstream license.

### Console and UART output

Console and UART output are independent. Choose the destination in your C
program; call both helpers to send a character to both:

```c
#include <virt16.h>

int main(void) {
    virt16_putchar('A');      // console
    virt16_uart_putchar('A'); // UART
    return 0;
}
```

`virt16_uart_putchar` waits for the transmit-ready status and sends the low
8 bits. The VM's UART writes them to standard output; it is always ready and
does not model baud rate or receive. Other implementations may behave
differently. Programs that relied on automatic console mirroring must be
updated and recompiled to send to UART explicitly. Alternatively, define
`VIRT16_CONSOLE_UART` before including `<virt16.h>` to send all console helper
output to UART as well. This is a per-program compile-time setting; it does not
change the UART hardware interface.

### Formatted output

Include `<stdio.h>` to use `printf`, which writes to the console through
`virt16_putchar` and follows the `VIRT16_CONSOLE_UART` option, or `snprintf`,
which writes to a caller-provided buffer. Both return the number of characters
that would be written, or -1 for an unsupported format or a count above 32767.
Output already written before an error is not undone. `snprintf` writes at
most `size - 1` characters and terminates the buffer when `size` is nonzero;
`snprintf(NULL, 0, ...)` can be used to calculate the required length.

Supported conversions are `%d`, `%i`, `%u`, `%x`, `%X`, `%o`, `%c`, `%s`
and `%%`. Integer conversions also accept `l` for `long`, a decimal field
width, and `0` padding (for example `%05ld`). Strings accept a decimal field
width and precision, such as `%8.3s`. Other flags, dynamic widths, numeric
precision, other length modifiers and floating-point conversions are not
supported.

`<ctype.h>` provides the standard character classification functions and
`tolower`/`toupper`, using ASCII rules without locale support. As in standard
C, pass `EOF` or a value representable as `unsigned char`.

### Memory and strings

`<stdlib.h>` provides `malloc`, `free`, `calloc`, `realloc`, `strtol`,
`strtoul`, `atoi` and `atol`. The conversion functions set `errno` to
`ERANGE` on overflow and `EINVAL` for an invalid base; successful conversions
do not clear it. Include `<errno.h>` to inspect it.

Including `<stdlib.h>` reserves a heap of 2,048 words (4 KiB) in global
memory. Define `VIRT16_HEAP_WORDS` before including it to choose a size from
2 to 32,767 words. Allocations use first fit; freed adjacent blocks are
combined. `malloc(0)` and `calloc` with a zero size return null, as does a
failed allocation. `realloc(p, 0)` frees `p` and returns null. Allocation is
not reentrant and must not be used concurrently from interrupt handlers.
The compiler reserves the pool against other globals, but does not check
total stack usage: a stack overflow can still corrupt the heap.

`<string.h>` provides `memcpy`, `memmove`, `memset`, `memcmp`, `memchr`,
`strlen`, `strcmp`, `strncmp`, `strcpy`, `strncpy`, `strcat`, `strncat`,
`strchr`, `strrchr` and `strstr`. Sizes count 16-bit C bytes, not 8-bit
host bytes.

```c
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

int main(void) {
    char *message = malloc(16 * sizeof(*message));
    if (!message)
        return 1;
    strcpy(message, "Hello Virt16");
    printf("%s\n", message);
    free(message);
    return 0;
}
```

### Target conventions and limits

- `sizeof` and addresses count 16-bit words. Two-word values store the low
  word first. Ordinary literals store one word per UTF-8 source byte, and
  numeric escapes such as `"\x1234"` can use the full word.
- Scalar arguments use R0-R3 when they fit. Remaining arguments, records
  and unnamed variadic arguments go on the stack. A record result takes a
  hidden first pointer. R12 is the frame pointer. Use `VIRT16_ISR` for
  interrupt handlers, which save registers and flags and return with `RETI`.
- Code ends before `0x2900`. Globals start at `0x4000`; a global named
  `__place_3100__font` instead starts at `0x3100`. The stack grows down from
  `0xFF00`. The compiler checks individual frames, not total stack use across
  calls, interrupts or dynamic allocations. VLAs use stack space until return.
- This is a freestanding C subset, not a conforming hosted implementation.
  There are no exact 8-bit or 64-bit integer types. Bit-fields are limited
  to one word.
