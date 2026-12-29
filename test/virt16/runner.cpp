#include "virt16.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string_view>

using namespace Virt16;

static bool console(const virt16 &vm, int row, std::string_view text)
{
    return std::equal(text.begin(), text.end(), vm.memory + 0x2900 + row * 16);
}

static bool math_instructions()
{
    struct Case { unsigned short op, lhs, rhs, expected; };
    const Case cases[] = {
        {0, 0xffff, 2, 0xfffe}, {1, 0xffff, 2, 0xffff},
        {2, 0xffff, 2, 1}, {3, 0xfff9, 3, 0xfffe},
        {4, 0xfff9, 3, 21843}, {5, 0xfff9, 3, 0xffff},
        {6, 0xfff9, 3, 0}, {3, 0x8000, 0xffff, 0x8000},
        {5, 0x8000, 0xffff, 0},
        {3, 42, 0, 0xffff}, {4, 42, 0, 0xffff},
        {5, 42, 0, 42}, {6, 42, 0, 42},
    };
    for (const auto &test : cases) {
        for (int dest : {R0, R1, R2}) {
            virt16 vm;
            unsigned instruction = (0x1fu << 27) | (dest << 22) | (R1 << 17) |
                                   (R2 << 12) | test.op;
            vm.memory[0] = instruction >> 16;
            vm.memory[1] = instruction;
            vm.registers[R1] = test.lhs;
            vm.registers[R2] = test.rhs;
            vm.z = vm.g = vm.c = true;
            vm.step();
            if (vm.registers[dest] != test.expected || !vm.z || !vm.g || !vm.c ||
                vm.e || vm.l || vm.pc != 2)
                return false;
        }
    }
    virt16 invalid;
    invalid.memory[0] = (0x1f << 11);
    invalid.memory[1] = 7;
    invalid.registers[R0] = 0x1234;
    invalid.start();
    invalid.step();
    if (invalid.is_running() || invalid.pc != 0 || invalid.registers[R0] != 0x1234)
        return false;
    return true;
}

// Re-enter the compiled timer handler with each possible CMP, carry and zero state.
static bool preserves_context(const virt16 &image)
{
    for (int flags = 0; flags < 12; ++flags) {
        virt16 vm = image;
        vm.memory[IO_TPER] = 0;
        vm.pc = vm.memory[IO_TVEC];
        vm.i = false;
        vm.z = flags & 1;
        vm.c = flags & 2;
        vm.l = flags / 4 == 0;
        vm.e = flags / 4 == 1;
        vm.g = flags / 4 == 2;
        for (int i = 0; i < REGISTER_COUNT; ++i)
            vm.registers[i] = 0x1234 + i;
        vm.registers[SP] = 0xfefe;
        vm.memory[vm.registers[SP]] = image.pc - 2;
        vm.start();
        for (int n = 0; n < 1000 && vm.is_running() && !vm.i; ++n)
            vm.step();
        if (!vm.i || vm.pc != image.pc || vm.registers[SP] != 0xfeff ||
            vm.z != bool(flags & 1) || vm.c != bool(flags & 2) ||
            vm.l != (flags / 4 == 0) || vm.e != (flags / 4 == 1) || vm.g != (flags / 4 == 2))
            return false;
        for (int i = 0; i < REGISTER_COUNT; ++i)
            if (i != SP && vm.registers[i] != 0x1234 + i)
                return false;
    }
    return true;
}

static bool run(virt16 &vm, std::string_view name)
{
    if (name == "math_test" && !math_instructions())
        return false;
    if (name == "uart") {
        virt16 probe;
        probe.memory[0] = 0x17 << 11; // PUSH R0
        probe.registers[SP] = IO_UART_TX + 1;
        probe.registers[R0] = 'P';
        probe.step();
        if (probe.memory[IO_UART_TX] != 'P')
            return false;
    }
    if (name == "interrupt")
        vm.input(0xabcd);
    vm.start();
    if (name == "pi") {
        vm.run_for_steps(100000000);
        return !vm.is_running() && vm.registers[R0] == 0 &&
               (vm.memory[vm.pc] >> 11) == 0x19 && console(vm, 15, "n=100: 3.151491");
    }
    if (name == "mandelbrot" || name == "mandelbrot_fast") {
        std::array<unsigned short, 384> font;
        std::copy_n(vm.memory + 0x3100, font.size(), font.begin());
        auto frame = [&vm, &font](unsigned short base) {
            for (int batch = 0; batch < 40000 && vm.is_running(); ++batch) {
                vm.run_for_steps(10000);
                if (vm.memory[IO_DISP] == base)
                    return std::equal(font.begin(), font.end(), vm.memory + 0x3100);
            }
            return false;
        };
        if (!frame(0x3c00) || vm.memory[0x3c00] != 0x0250 ||
            vm.memory[0x3c00 + 16 * 32 + 20] != 0 ||
            vm.memory[0x3c00 + 16 * 32 + 28] != 0x0490)
            return false;
        std::array<unsigned short, 1024> initial;
        std::copy_n(vm.memory + 0x3c00, initial.size(), initial.begin());
        vm.input(4);
        if (!frame(0x3800) || std::equal(initial.begin(), initial.end(), vm.memory + 0x3800))
            return false;
        vm.input(6);
        if (!frame(0x3c00) || !std::equal(initial.begin(), initial.end(), vm.memory + 0x3c00))
            return false;
        vm.input(5);
        if (!frame(0x3800) || std::equal(initial.begin(), initial.end(), vm.memory + 0x3800))
            return false;
        vm.input(0);
        if (!frame(0x3c00) || !std::equal(initial.begin(), initial.end(), vm.memory + 0x3c00))
            return false;
        vm.input(2);
        if (!frame(0x3800) || std::equal(initial.begin(), initial.end(), vm.memory + 0x3800))
            return false;
        vm.input(8);
        if (!frame(0x3c00) || !std::equal(initial.begin(), initial.end(), vm.memory + 0x3c00))
            return false;
        vm.input(5);
        if (!frame(0x3800))
            return false;
        vm.input(15);
        if (!frame(0x3c00) || !std::equal(initial.begin(), initial.end(), vm.memory + 0x3c00))
            return false;
        vm.input(4);
        for (int n = 0; n < 1000 && vm.is_running() && (vm.memory[IO_IN_STATUS] & 1); ++n)
            vm.run_for_steps(1000);
        if (vm.memory[IO_IN_STATUS] & 1)
            return false;
        vm.run_for_steps(10000);
        if (!vm.is_running() || vm.memory[IO_DISP] != 0x3c00)
            return false;
        vm.input(6);
        return frame(0x3800) && std::equal(initial.begin(), initial.end(), vm.memory + 0x3800) &&
               !(vm.memory[IO_IN_STATUS] & 1);
    }
    if (name == "cube_c") {
        for (int n = 0; n < 10000 && !vm.i; ++n)
            vm.step();
        if (!vm.i || vm.memory[IO_TPER] != 0x3000 || !vm.memory[IO_TVEC])
            return false;
        vm.i = false;
        vm.memory[IO_TPER] = 0;
        vm.run_for_steps(200000);
        if (vm.memory[IO_DISP] != 0x3000)
            return false;
        vm.memory[IO_TIME] = 0;
        vm.memory[IO_TPER] = 0x3000;
        vm.i = true;
    }
    if (name == "fib" || name == "cube_c") {
        for (int batch = 0; batch < 20000 && vm.is_running(); ++batch) {
            vm.run_for_steps(1000);
            if (name == "fib") {
                if (console(vm, 0, "** TIMER FIRED **"))
                    return vm.is_running();
            } else if (vm.memory[IO_DISP] == 0x3400) {
                // The first frame is an unrotated square, centered at (16,16).
                for (int i = 8; i <= 24; ++i)
                    if (!vm.memory[0x3400 + 8 * 32 + i] || !vm.memory[0x3400 + i * 32 + 24])
                        return false;
                return vm.is_running();
            }
        }
        return false;
    }

    vm.run_for_steps(2000000);
    if (name == "math_test")
        return !vm.is_running() && vm.memory[0x300] == 0xbeef;
    if (name == "test" || name == "io_test" || name == "interrupt_test") {
        int rows = name == "test" ? 16 : 5;
        if (vm.is_running() || (vm.memory[vm.pc] >> 11) != 0x19)
            return false;
        if (name != "interrupt_test" && vm.memory[0x300] != 0xbeef)
            return false;
        std::string_view suffix = " : PASS";
        for (int row = 0; row < rows; ++row)
            if (!std::equal(suffix.begin(), suffix.end(), vm.memory + 0x2908 + row * 16))
                return false;
        return true;
    }
    if (vm.is_running() || vm.registers[R0] != 0 || (vm.memory[vm.pc] >> 11) != 0x19)
        return false;
    if (name == "interrupt")
        return preserves_context(vm);
    if (name == "hello_c")
        return console(vm, 0, "Hello from C!") && console(vm, 1, "fib(10) = 55");
    if (name == "printf_demo")
        return console(vm, 0, "int=-123") && console(vm, 1, "uint=65535") &&
               console(vm, 2, "hex=BEEF") && console(vm, 3, "oct=777") &&
               console(vm, 4, "long=-123456") && console(vm, 5, "str=     Vir") &&
               console(vm, 6, "char=A %");
    if (name == "strings_demo")
        return console(vm, 0, "HELLO WORLD") && console(vm, 1, "len=11") &&
               console(vm, 2, "found=WORLD");
    if (name == "text_stats")
        return console(vm, 0, "letters=2") && console(vm, 1, "digits=1") &&
               console(vm, 2, "spaces=1") && console(vm, 3, "punct=1");
    if (name == "alloc_demo")
        return console(vm, 0, "vals=10,50") && console(vm, 1, "zero=0");
    if (name == "long_demo")
        return console(vm, 0, "1000*200=200000") && console(vm, 1, "30k+40k=70000") &&
               console(vm, 2, "0-1=-1") && console(vm, 3, "neg<0 OK") &&
               console(vm, 4, "65536=65536") && console(vm, 5, "done");
    return true;
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;
    virt16 vm;
    vm.load_program(argv[1]);
    if (!run(vm, argv[2])) {
        std::fprintf(stderr, "%s failed: PC=%04x R0=%u running=%d\n", argv[2], vm.pc,
                     vm.registers[R0], vm.is_running());
        return 1;
    }
}
