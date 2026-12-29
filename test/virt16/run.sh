set -eu

sh test/virt16/frontend64.sh

work=$(mktemp -d test/virt16/build-XXXXXX)
trap 'rm -rf "$work"' EXIT
vm=../virt16vm/src/vm
TMPDIR="$PWD/$work" ${CXX:-c++} -std=c++17 -O2 -I"$vm" test/virt16/runner.cpp "$vm/virt16.cpp" -o "$work/runner"

assembler="$PWD/../tools/bin/virt16as"
sh test/virt16/layout.sh "$work"
for source in test/virt16/*.c ../programs/*.c ../programs/demo/*.c ../programs/tests/*.c; do
    name=$(basename "$source" .c)
    case "$source" in
        ../programs/cube.c) name=cube_c ;;
        ../programs/demo/long.c) name=long_demo ;;
        ../programs/demo/printf.c) name=printf_demo ;;
        ../programs/demo/strings.c) name=strings_demo ;;
        ../programs/demo/text_manipulation.c) name=text_stats ;;
        ../programs/demo/allocs.c) name=alloc_demo ;;
    esac
    for target in -mvirt16b -mvirt16b-m; do
        echo "Testing $source ($target)"
        ./chibicc "$target" -Iinclude -o "$work/$name.asm" "$source"
        (
            cd "$work"
            if ! "$assembler" "$name.asm" >assembly.log 2>&1; then
                tail -30 assembly.log
                exit 1
            fi
            if grep 'Error' assembly.log; then exit 1; fi
            if [ "$name" = uart ]; then
                ./runner "build/$name.bin" "$name" >uart.out
                printf 'PA\000' >uart.expected
                cmp uart.expected uart.out
            elif [ "$name" = uart_console ]; then
                ./runner "build/$name.bin" "$name" >uart.out
                printf 'Hi\n42 002a' >uart.expected
                cmp uart.expected uart.out
            elif [ "$name" = pi ]; then
                ./runner "build/$name.bin" "$name" >pi.out
                grep -Fx 'n=0: 4.000000' pi.out >/dev/null
                grep -Fx 'n=1: 2.666667' pi.out >/dev/null
            else
                ./runner "build/$name.bin" "$name"
            fi
        )
    done
done

for source in ../programs/tests/*.asm; do
    name=$(basename "$source" .asm)
    case "$name" in
        instructions) name=test ;;
        interrupt) name=interrupt_test ;;
        math) name=math_test ;;
    esac
    echo "Testing $source"
    if ! "$assembler" "$source" -o "$work/build/$name.bin" >"$work/assembly.log" 2>&1; then
        tail -30 "$work/assembly.log"
        exit 1
    fi
    if grep 'Error' "$work/assembly.log"; then exit 1; fi
    "$work/runner" "$work/build/$name.bin" "$name"
done

reject() {
    echo "$1" >"$work/invalid.c"
    if ./chibicc -o "$work/invalid.asm" "$work/invalid.c" 2>"$work/error"; then
        echo "Unexpectedly compiled: $1" >&2
        exit 1
    fi
    grep -q "$2" "$work/error" || {
        cat "$work/error"
        exit 1
    }
}
reject 'int main(void) { return 18446744073709551616ULL; }' 'exceeds 64 bits'
reject 'float x; int main(void) {}' 'floating point'
reject '_Atomic int x; int main(void) {}' 'atomic types'
reject '#include <float.h>' 'Virt16 does not support floating point'
reject '#include <stdatomic.h>' 'Virt16 does not support atomics'
reject '__attribute__((interrupt)) int bad(void) {}' 'interrupt handler'
reject 'long f(long); int f(int x) {return x;} int main(void) {}' 'conflicting types'
reject 'int x = 2; int x = 3; int main(void) {}' 'redefinition'
reject 'int a[-1]; int main(void) {}' 'invalid array size'
reject 'long a[32768]; int main(void) {}' 'invalid array size'
reject 'int __place_0000__x = 1; int main(void) {}' 'overlaps code'
reject 'int __place_3000__a[4], __place_3003__b; int main(void) {}' 'overlapping globals'
reject 'int __place_FF02__x = 1; int main(void) {}' 'overlaps I/O page'
reject 'int x[40000]; int main(void) {int y[10000];}' 'stack frame too large'
