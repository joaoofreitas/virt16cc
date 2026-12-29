#include "chibicc.h"

// Virt16 calling convention
//   R0        : first arg / return value
//   R1        : second arg / lhs in binary ops
//   R2, R3    : third and fourth args
//   R12       : frame pointer (callee-saved by convention)
//   R13-R15   : scratch temporaries (caller-clobbered)
//   SP        : stack pointer
//
// Scalars use R0-R3 when they fit (long takes two slots). Structs, overflow
// and unnamed variadic args go on the stack. Struct results use a hidden pointer.
// The caller pushes extra args in reverse order (argN first) before the CALL so that
// after CALL+prologue they appear at positive offsets above the frame:
//
// Stack frame layout (offsets relative to R12 after prologue):
//   memory[R12 + 2 + k] : stack arg (ARG_REG_MAX + k), k = 0, 1, ...
//   memory[R12 + 1]     : return address (pushed by CALL)
//   memory[R12 + 0]     : saved caller R12 (pushed by PUSH R12)
//   memory[R12 - 1]     : first local (var->offset = -1)
//   memory[R12 - 2]     : second local (var->offset = -2)
//   ...
//   SP = R12 - stack_size

#define ARG_REG_MAX 4

enum
{
    DISP_REG,
    TIME_REG,
    TPER_REG,
    TVEC_REG,
    IVEC_REG,
    IN_DATA_REG,
    IN_STATUS_REG,
    UART_TX_REG,
    UART_STATUS_REG,
    CON_REG,
    FONT_REG,
    REG_COUNT,
};

static char* register_names[REG_COUNT] = {
    "VIRT16_DISP_ADDR",
    "VIRT16_TIME_ADDR",
    "VIRT16_TPER_ADDR",
    "VIRT16_TVEC_ADDR",
    "VIRT16_IVEC_ADDR",
    "VIRT16_IN_DATA_ADDR",
    "VIRT16_IN_STATUS_ADDR",
    "VIRT16_UART_TX_ADDR",
    "VIRT16_UART_STATUS_ADDR",
    "VIRT16_CON_ADDR",
    "VIRT16_FONT_ADDR",
};

static struct
{
    int graphics, console, font;
    int globals_base, stack_top, io_page_base;
    int regs[REG_COUNT];
} layout;

static FILE* output_file;
static int depth;
static Obj* current_fn;

static Obj* globals;
static int code_words;
static int data_end;

static const char* argregs[ARG_REG_MAX] = {"R0", "R1", "R2", "R3"};

static void gen_expr(Node* node);
static void gen_stmt(Node* node);
static void call_runtime(char* name);

__attribute__((format(printf, 1, 2))) static void println(char* fmt, ...)
{
    if (*fmt == ' ')
        code_words += 2;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(output_file, fmt, ap);
    va_end(ap);
    fprintf(output_file, "\n");
}

static int count(void)
{
    static int i = 1;
    return i++;
}

int align_to(int n, int align)
{
    return (n + align - 1) / align * align;
}

static bool is_long_ty(Type* ty)
{
    return ty && ty->kind == TY_LONG;
}

static void push(void)
{
    println("    PUSH R0");
    depth++;
}

static void pop(const char* reg)
{
    println("    POP %s", reg);
    depth--;
}

// Push a 32-bit value (R0=lo, R1=hi) onto the stack. Lo ends up on top.
static void push32(void)
{
    println("    PUSH R1"); // hi first (deeper)
    println("    PUSH R0"); // lo on top
    depth += 2;
}

// Pop a 32-bit value: lo from top into `lo`, hi from below into `hi`.
static void pop32(const char* lo, const char* hi)
{
    println("    POP %s", lo);
    println("    POP %s", hi);
    depth -= 2;
}

static bool record_type(Type* ty)
{
    return ty->kind == TY_STRUCT || ty->kind == TY_UNION;
}

static Obj* definition(char* name)
{
    for (Obj* v = globals; v; v = v->next)
        if (v->is_definition && !strcmp(name, v->name))
            return v;
    return NULL;
}

static void address(Obj* var, int reg)
{
    if (var->is_local)
    {
        println("    LOAD R%d, #%d", reg, var->offset & 0xffff);
        println("    ADD R%d, R12, R%d", reg, reg);
        return;
    }
    Obj* def = definition(var->name);
    if (!def)
        error("undefined symbol: %s", var->name);
    if (def->is_function)
        println("    LOAD R%d, #.cc_%s", reg, def->name);
    else
        println("    LOAD R%d, #%d", reg, def->offset);
}

// Emit the address of node into R0.
static void gen_addr(Node* node)
{
    switch (node->kind)
    {
    case ND_VAR:
        address(node->var, 0);
        if (node->var->ty->kind == TY_VLA)
            println("    LOAD R0, R0");
        return;
    case ND_DEREF:
        gen_expr(node->lhs);
        return;
    case ND_COMMA:
        gen_expr(node->lhs);
        gen_addr(node->rhs);
        return;
    case ND_MEMBER:
    {
        gen_addr(node->lhs);
        if (node->member->offset != 0)
        {
            println("    LOAD R13, #%d", node->member->offset);
            println("    ADD R0, R0, R13");
        }
        return;
    }
    case ND_FUNCALL:
    case ND_ASSIGN:
    case ND_CAST:
    case ND_STMT_EXPR:
    case ND_COND:
        if (node->ty->kind == TY_STRUCT || node->ty->kind == TY_UNION)
        {
            gen_expr(node);
            return;
        }
        break;
    case ND_VLA_PTR:
    {
        address(node->var, 0);
        return;
    }
    default:
        break;
    }
    error_tok(node->tok, "not an lvalue");
}

// Load the value at the address held in R0 into R0 (or R0:R1 for 32-bit long).
static void load(Type* ty)
{
    switch (ty->kind)
    {
    case TY_ARRAY:
    case TY_STRUCT:
    case TY_UNION:
    case TY_FUNC:
    case TY_VLA:
        // Aggregates: keep address in R0 rather than dereferencing.
        return;
    case TY_LONG:
        // 32-bit: R0=addr → R0=lo_word (at addr), R1=hi_word (at addr+1).
        println("    LOAD R13, #1");
        println("    ADD R13, R0, R13"); // R13 = addr + 1
        println("    LOAD R1, R13");     // R1 = hi word
        println("    LOAD R0, R0");      // R0 = lo word
        return;
    default:
        println("    LOAD R0, R0");
        return;
    }
}

// Copy R0 to R2, returning the destination address.
static void copy_record(int size)
{
    if (size)
    {
        int c = count();
        println("    MOV R13, R2");
        println("    LOAD R14, #%d", size);
        println(".Lcopy_%d:", c);
        println("    LOAD R15, R0");
        println("    STORE R13, R15");
        println("    INC R0");
        println("    INC R13");
        println("    DEC R14");
        println("    JZ .Lcopied_%d", c);
        println("    JMP .Lcopy_%d", c);
        println(".Lcopied_%d:", c);
    }
    println("    MOV R0, R2");
}

static void bitfield(Member* m, bool write)
{
    int mask = (1 << m->bit_width) - 1;
    if (!write && m->bit_offset)
    {
        println("    LOAD R13, #%d", m->bit_offset);
        println("    SHR R0, R0, R13");
    }
    println("    LOAD R13, #%d", mask);
    println("    AND R0, R0, R13");
    if (write)
    {
        println("    LOAD R13, #%d", m->bit_offset);
        println("    SHL R3, R0, R13");
        println("    LOAD R14, R2");
        println("    LOAD R13, #%d", ~(mask << m->bit_offset) & 0xffff);
        println("    AND R14, R14, R13");
        println("    OR R14, R14, R3");
        println("    STORE R2, R14");
    }
    bool sign = !m->ty->is_unsigned && m->ty->kind != TY_BOOL;
    if (sign)
    {
        println("    LOAD R13, #%d", 1 << (m->bit_width - 1));
        println("    XOR R0, R0, R13");
        println("    SUB R0, R0, R13");
    }
    if (is_long_ty(m->ty))
    {
        println("    LOAD R1, #0");
        if (sign)
        {
            println("    LOAD R13, #15");
            println("    SHR R13, R0, R13");
            println("    SUB R1, R1, R13");
        }
    }
}

static void assign(Node* node)
{
    Node* lhs = node->lhs;
    if (lhs->kind == ND_VAR || lhs->kind == ND_VLA_PTR)
    {
        gen_expr(node->rhs);
        address(lhs->var, 2);
    }
    else
    {
        gen_addr(lhs);
        push();
        gen_expr(node->rhs);
        pop("R2");
    }
    if (record_type(lhs->ty))
    {
        copy_record(lhs->ty->size);
        return;
    }
    if (lhs->kind == ND_MEMBER && lhs->member->is_bitfield)
    {
        bitfield(lhs->member, true);
        return;
    }
    println("    STORE R2, R0");
    if (is_long_ty(lhs->ty))
    {
        println("    INC R2");
        println("    STORE R2, R1");
    }
}

static void test(Node* node)
{
    gen_expr(node);
    if (is_long_ty(node->ty))
        println("    OR R0, R0, R1");
    println("    LOAD R13, #0");
    println("    CMP R0, R13");
}

static bool in_registers(Type* ty, int* used)
{
    int words = is_long_ty(ty) ? 2 : 1;
    if (record_type(ty) || *used + words > ARG_REG_MAX)
        return false;
    *used += words;
    return true;
}

static void push_args(Node* arg, bool stack)
{
    if (!arg)
        return;
    push_args(arg->next, stack);
    if (arg->pass_by_stack != stack)
        return;
    gen_expr(arg);
    if (record_type(arg->ty))
    {
        println("    LOAD R2, #%d", arg->ty->size);
        println("    SUB SP, SP, R2");
        println("    MOV R2, SP");
        copy_record(arg->ty->size);
        depth += arg->ty->size;
    }
    else if (is_long_ty(arg->ty))
    {
        push32();
    }
    else
    {
        push();
    }
}

static void gen_call(Node* node)
{
    Obj* fn = node->lhs->kind == ND_VAR ? node->lhs->var : NULL;
    bool direct = fn && fn->is_function;
    if (direct && !strcmp(fn->name, "alloca") && !definition(fn->name))
    {
        gen_expr(node->args);
        // Move live expression temporaries below the new allocation.
        println("    MOV R14, SP");
        println("    SUB SP, SP, R0");
        println("    MOV R0, SP");
        for (int i = 0; i < depth; i++)
        {
            println("    LOAD R13, R14");
            println("    STORE R0, R13");
            println("    INC R14");
            println("    INC R0");
        }
        return;
    }

    int first = record_type(node->ty) ? 1 : 0;
    int used = first;
    Type* param = node->func_ty->params;
    for (Node* a = node->args; a; a = a->next)
    {
        a->pass_by_stack = (!param && !node->func_ty->is_oldstyle) || !in_registers(a->ty, &used);
        if (param)
            param = param->next;
    }
    int base = depth;
    push_args(node->args, true);
    if (!direct)
    {
        gen_expr(node->lhs);
        push();
    }
    push_args(node->args, false);
    for (int i = first; i < used; i++)
        pop(argregs[i]);
    if (first)
        address(node->ret_buffer, 0);
    if (direct)
    {
        Obj* def = definition(fn->name);
        if ((def && def->is_interrupt) || fn->is_interrupt)
            error_tok(node->tok, "not a callable function: %s", fn->name);
        println("    CALL .cc_%s", fn->name);
    }
    else
    {
        pop("R15");
        call_runtime("icall");
    }
    if (depth != base)
    {
        println("    LOAD R13, #%d", depth - base);
        println("    ADD SP, SP, R13");
        depth = base;
    }
}

static void gen_expr(Node* node)
{
    int64_t value;
    if (node->ty && const_value(node, &value))
    {
        println("    LOAD R0, #%d", (uint16_t)value);
        if (is_long_ty(node->ty))
            println("    LOAD R1, #%d", (uint16_t)(value >> 16));
        return;
    }
    switch (node->kind)
    {
    case ND_NULL_EXPR:
        return;

    case ND_NEG:
        gen_expr(node->lhs);
        if (is_long_ty(node->ty))
        {
            call_runtime("neg32");
        }
        else
        {
            println("    LOAD R13, #0x0000");
            println("    SUB R0, R13, R0");
        }
        return;

    case ND_VAR:
    case ND_MEMBER:
        gen_addr(node);
        if (node->kind == ND_MEMBER && node->member->is_bitfield)
        {
            println("    LOAD R0, R0");
            bitfield(node->member, false);
        }
        else
        {
            load(node->ty);
        }
        return;

    case ND_DEREF:
        gen_expr(node->lhs);
        load(node->ty);
        return;

    case ND_ADDR:
        gen_addr(node->lhs);
        return;

    case ND_ASSIGN:
        assign(node);
        return;

    case ND_STMT_EXPR:
        for (Node* n = node->body; n; n = n->next)
            gen_stmt(n);
        return;

    case ND_COMMA:
        gen_expr(node->lhs);
        gen_expr(node->rhs);
        return;

    case ND_CAST:
        gen_expr(node->lhs);
        if (node->ty->kind == TY_BOOL)
        {
            int c = count();
            // For a long source, OR the hi word into lo to check non-zero.
            if (is_long_ty(node->lhs->ty))
                println("    OR R0, R0, R1");
            println("    LOAD R13, #0x0000");
            println("    CMP R0, R13");
            println("    LOAD R0, #0");
            println("    JE .Lcast_false_%d", c);
            println("    LOAD R0, #1");
            println(".Lcast_false_%d:", c);
        }
        else if (is_long_ty(node->ty) && !is_long_ty(node->lhs->ty))
        {
            // Widen 16-bit value in R0 to 32-bit R0:R1.
            int c = count();
            if (node->lhs->ty->is_unsigned || node->lhs->ty->base)
            {
                println("    LOAD R1, #0"); // zero-extend
            }
            else
            {
                // Sign-extend: if R0 >= 0x8000, R1=0xFFFF, else R1=0.
                println("    LOAD R1, #0");
                println("    LOAD R13, #32768");
                println("    CMP R0, R13");
                println("    JL .Lsext32_%d", c); // R0 < 32768: positive
                println("    LOAD R1, #0xFFFF");
                println(".Lsext32_%d:", c);
            }
        }
        else if (!is_long_ty(node->ty) && is_long_ty(node->lhs->ty))
        {
            // Truncate 32-bit R0:R1 to 16-bit R0 — R1 discarded, R0 is already lo word.
        }
        // long→long or same-size casts: no extra work needed.
        return;

    case ND_NOT:
    {
        test(node->lhs);
        int c = count();
        println("    LOAD R0, #1");
        println("    JE .Lnot_end_%d", c);
        println("    LOAD R0, #0");
        println(".Lnot_end_%d:", c);
        return;
    }

    case ND_BITNOT:
        gen_expr(node->lhs);
        println("    NOT R0, R0");
        if (is_long_ty(node->ty))
            println("    NOT R1, R1");
        return;

    case ND_LOGAND:
    {
        int c = count();
        test(node->lhs);
        println("    JE .Lfalse_%d", c);
        test(node->rhs);
        println("    JE .Lfalse_%d", c);
        println("    LOAD R0, #1");
        println("    JMP .Llogand_end_%d", c);
        println(".Lfalse_%d:", c);
        println("    LOAD R0, #0");
        println(".Llogand_end_%d:", c);
        return;
    }

    case ND_LOGOR:
    {
        int c = count();
        test(node->lhs);
        println("    JNE .Ltrue_%d", c);
        test(node->rhs);
        println("    JNE .Ltrue_%d", c);
        println("    LOAD R0, #0");
        println("    JMP .Llogor_end_%d", c);
        println(".Ltrue_%d:", c);
        println("    LOAD R0, #1");
        println(".Llogor_end_%d:", c);
        return;
    }

    case ND_COND:
    {
        int c = count();
        test(node->cond);
        println("    JE .Lelse_%d", c);
        gen_expr(node->then);
        println("    JMP .Lcond_end_%d", c);
        println(".Lelse_%d:", c);
        gen_expr(node->els);
        println(".Lcond_end_%d:", c);
        return;
    }

    case ND_FUNCALL:
        gen_call(node);
        return;

    case ND_LABEL_VAL:
        println("    LOAD R0, #%s", node->unique_label);
        return;

    case ND_CAS:
    case ND_EXCH:
        error_tok(node->tok, "atomic operations not supported");
        return;

    case ND_MEMZERO:
    {
        int size = node->var->ty->size;
        if (!size)
            return;
        address(node->var, 0);
        println("    LOAD R13, #0");
        int c = count();
        if (size > 1)
        {
            println("    LOAD R14, #%d", size);
            println(".Lzero_%d:", c);
        }
        println("    STORE R0, R13");
        if (size > 1)
        {
            println("    INC R0");
            println("    DEC R14");
            println("    JZ .Lzero_end_%d", c);
            println("    JMP .Lzero_%d", c);
            println(".Lzero_end_%d:", c);
        }
        return;
    }

    default:
        break;
    }

    bool op_is_long = is_long_ty(node->lhs->ty);

    if (!op_is_long && const_value(node->rhs, &value))
    {
        gen_expr(node->lhs);
        if (node->kind == ND_MUL && value > 0 && !(value & (value - 1)))
        {
            if (value != 1)
            {
                println("    LOAD R13, #%d", __builtin_ctz((unsigned)value));
                println("    SHL R0, R0, R13");
            }
            return;
        }
        println("    MOV R1, R0");
        println("    LOAD R0, #%d", (uint16_t)value);
    }
    else if (op_is_long)
    {
        // 32-bit binary op: lhs→R0:R1, push both; rhs→R0:R1; pop lhs into R2:R3.
        // After: R0=rhs_lo, R1=rhs_hi, R2=lhs_lo, R3=lhs_hi.
        gen_expr(node->lhs);
        push32();
        gen_expr(node->rhs);
        pop32("R2", "R3");
    }
    else
    {
        // 16-bit binary op: lhs→R0, push; rhs→R0; pop lhs into R1.
        gen_expr(node->lhs);
        push();
        gen_expr(node->rhs);
        pop("R1");
    }

    switch (node->kind)
    {
    case ND_ADD:
        if (op_is_long)
            call_runtime("add32");
        else
            println("    ADD R0, R1, R0");
        return;
    case ND_SUB:
        if (op_is_long)
            call_runtime("sub32");
        else
            println("    SUB R0, R1, R0");
        return;
    case ND_MUL:
        if (math_extended && op_is_long)
        {
            println("    MULHU R4, R2, R0");
            println("    MUL R5, R2, R1");
            println("    ADD R4, R4, R5");
            println("    MUL R5, R3, R0");
            println("    ADD R1, R4, R5");
            println("    MUL R0, R2, R0");
        }
        else if (math_extended)
            println("    MUL R0, R1, R0");
        else if (op_is_long)
            call_runtime("mul32");
        else
            call_runtime("mul16");
        return;
    case ND_DIV:
    case ND_MOD:
        if (math_extended && !op_is_long)
        {
            char* op = node->kind == ND_DIV ? "DIV" : "REM";
            println("    %s%s R0, R1, R0", op, node->ty->is_unsigned ? "U" : "");
            return;
        }
        if (node->ty->is_unsigned)
            call_runtime(op_is_long ? "udiv32" : "udiv16");
        else
            call_runtime(op_is_long ? "sdiv32" : "sdiv16");
        if (node->kind == ND_MOD)
        {
            println("    MOV R0, R4");
            if (op_is_long)
                println("    MOV R1, R5");
        }
        return;
    case ND_BITAND:
        if (op_is_long)
            println("    AND R1, R3, R1");
        println("    AND R0, R%s, R0", op_is_long ? "2" : "1");
        return;
    case ND_BITOR:
        if (op_is_long)
            println("    OR R1, R3, R1");
        println("    OR R0, R%s, R0", op_is_long ? "2" : "1");
        return;
    case ND_BITXOR:
        if (op_is_long)
            println("    XOR R1, R3, R1");
        println("    XOR R0, R%s, R0", op_is_long ? "2" : "1");
        return;
    case ND_SHL:
        if (op_is_long)
            call_runtime("shl32"); // R2:R3 shifted left by R0 → R0:R1
        else
            println("    SHL R0, R1, R0");
        return;
    case ND_SHR:
        if (op_is_long)
        {
            if (node->lhs->ty->is_unsigned)
                call_runtime("shr32");
            else
                call_runtime("sar32");
        }
        else
        {
            if (node->lhs->ty->is_unsigned)
                println("    SHR R0, R1, R0");
            else
                call_runtime("sar16");
        }
        return;
    case ND_EQ:
    {
        int c = count();
        if (op_is_long)
        {
            // Equal if both lo and hi match.
            println("    CMP R2, R0");
            println("    JNE .Lcmp_ne_%d", c);
            println("    CMP R3, R1");
            println("    LOAD R0, #1");
            println("    JE .Lcmp_end_%d", c);
            println(".Lcmp_ne_%d:", c);
            println("    LOAD R0, #0");
        }
        else
        {
            println("    CMP R1, R0");
            println("    LOAD R0, #0");
            println("    JNE .Lcmp_end_%d", c);
            println("    LOAD R0, #1");
        }
        println(".Lcmp_end_%d:", c);
        return;
    }
    case ND_NE:
    {
        int c = count();
        if (op_is_long)
        {
            println("    CMP R2, R0");
            println("    JNE .Lcmp_ne_%d", c);
            println("    CMP R3, R1");
            println("    LOAD R0, #0");
            println("    JE .Lcmp_end_%d", c);
            println(".Lcmp_ne_%d:", c);
            println("    LOAD R0, #1");
        }
        else
        {
            println("    CMP R1, R0");
            println("    LOAD R0, #1");
            println("    JNE .Lcmp_end_%d", c);
            println("    LOAD R0, #0");
        }
        println(".Lcmp_end_%d:", c);
        return;
    }
    case ND_LT:
    case ND_LE:
    {
        int c = count();
        int l = op_is_long ? 3 : 1;
        int r = op_is_long ? 1 : 0;
        if (!node->lhs->ty->is_unsigned && !node->lhs->ty->base)
        {
            // CMP is unsigned. Flip the sign bits to order signed values.
            println("    LOAD R13, #32768");
            println("    XOR R%d, R%d, R13", l, l);
            println("    XOR R%d, R%d, R13", r, r);
        }
        println("    CMP R%d, R%d", l, r);
        if (op_is_long)
        {
            println("    JNE .Lcmp_low_%d", c);
            println("    CMP R2, R0");
            println(".Lcmp_low_%d:", c);
        }
        println("    LOAD R0, #1");
        println("    JL .Lcmp_end_%d", c);
        if (node->kind == ND_LE)
            println("    JE .Lcmp_end_%d", c);
        println("    LOAD R0, #0");
        println(".Lcmp_end_%d:", c);
        return;
    }
    default:
        error_tok(node->tok, "unsupported expression kind %d", node->kind);
    }
}

static void gen_stmt(Node* node)
{
    switch (node->kind)
    {
    case ND_IF:
    {
        int c = count();
        test(node->cond);
        println("    JE .Lelse_%d", c);
        gen_stmt(node->then);
        if (node->els)
        {
            println("    JMP .Lend_%d", c);
            println(".Lelse_%d:", c);
            gen_stmt(node->els);
            println(".Lend_%d:", c);
        }
        else
        {
            println(".Lelse_%d:", c);
        }
        return;
    }

    case ND_FOR:
    {
        int c = count();
        if (node->init)
            gen_stmt(node->init);
        println(".Lfor_begin_%d:", c);
        if (node->cond)
        {
            test(node->cond);
            println("    JE %s", node->brk_label);
        }
        gen_stmt(node->then);
        println("%s:", node->cont_label);
        if (node->inc)
            gen_expr(node->inc);
        println("    JMP .Lfor_begin_%d", c);
        println("%s:", node->brk_label);
        return;
    }

    case ND_DO:
    {
        int c = count();
        println(".Ldo_begin_%d:", c);
        gen_stmt(node->then);
        println("%s:", node->cont_label);
        test(node->cond);
        println("    JNE .Ldo_begin_%d", c);
        println("%s:", node->brk_label);
        return;
    }

    case ND_SWITCH:
    {
        gen_expr(node->cond);
        // Compare R0 against each case value.
        for (Node* n = node->case_next; n; n = n->case_next)
        {
            println("    LOAD R13, #%ld", n->begin & 0xFFFF);
            if (is_long_ty(node->cond->ty))
            {
                if (n->begin != n->end)
                    error_tok(n->tok, "long case ranges not supported");
                int c = count();
                println("    CMP R0, R13");
                println("    JNE .Lcase_%d", c);
                println("    LOAD R13, #%ld", (n->begin >> 16) & 0xffff);
                println("    CMP R1, R13");
                println("    JE %s", n->label);
                println(".Lcase_%d:", c);
            }
            else if (n->begin == n->end)
            {
                println("    CMP R0, R13");
                println("    JE %s", n->label);
            }
            else
            {
                println("    SUB R14, R0, R13");
                println("    LOAD R13, #%ld", (n->end - n->begin) & 0xffff);
                println("    CMP R14, R13");
                println("    JL %s", n->label);
                println("    JE %s", n->label);
            }
        }
        if (node->default_case)
            println("    JMP %s", node->default_case->label);
        else
            println("    JMP %s", node->brk_label);
        gen_stmt(node->then);
        println("%s:", node->brk_label);
        return;
    }

    case ND_CASE:
        println("%s:", node->label);
        gen_stmt(node->lhs);
        return;

    case ND_BLOCK:
        for (Node* n = node->body; n; n = n->next)
            gen_stmt(n);
        return;

    case ND_GOTO:
        println("    JMP %s", node->unique_label);
        return;

    case ND_GOTO_EXPR:
        gen_expr(node->lhs);
        println("    DEC R0");
        println("    DEC R0");
        println("    PUSH R0");
        println("    RET");
        return;

    case ND_LABEL:
        println("%s:", node->unique_label);
        gen_stmt(node->lhs);
        return;

    case ND_RETURN:
        if (node->lhs)
            gen_expr(node->lhs);
        if (node->lhs && record_type(current_fn->ty->return_ty))
        {
            address(current_fn->params, 2);
            println("    LOAD R2, R2");
            copy_record(current_fn->ty->return_ty->size);
        }
        println("    JMP .Lreturn_%s", current_fn->name);
        return;

    case ND_EXPR_STMT:
        gen_expr(node->lhs);
        return;

    case ND_ASM:
        println("    %s", node->asm_str);
        for (char* s = node->asm_str; *s; s++)
            if (*s == '\n')
                code_words += 2;
        return;

    default:
        error_tok(node->tok, "invalid statement");
    }
}

static void assign_lvar_offsets(Obj* fn)
{
    int used = 0;
    int top = 2;
    for (Obj* v = fn->params; v; v = v->next)
    {
        if (in_registers(v->ty, &used))
        {
            v->offset = -used;
        }
        else
        {
            v->offset = top;
            top += v->ty->size;
        }
    }
    fn->va_offset = top;
    int bottom = used;
    for (Obj* var = fn->locals; var; var = var->next)
    {
        if (var->align > 1)
            error("unsupported local alignment: %s", var->name);
        if (var->offset)
            continue;
        bottom += var->ty->size > 0 ? var->ty->size : 1;
        var->offset = -bottom;
    }
    // Even a single call needs the saved PC and frame pointer.
    if (bottom + 2 > layout.stack_top - data_end)
        error("stack frame too large: %s", fn->name);
    fn->stack_size = bottom;
}

// RET advances the saved PC by two words. The original CALL stays on the stack.
static void emit_icall(void)
{
    println(".rt_icall:");
    println("    DEC R15");
    println("    DEC R15");
    println("    PUSH R15");
    println("    RET");
}

static void negate_if_negative(int sign, int lo, bool wide)
{
    int c = count();
    println("    LOAD R13, #32768");
    println("    CMP R%d, R13", sign);
    println("    JL .Lpositive_%d", c);
    println("    LOAD R13, #0");
    println("    SUB R%d, R13, R%d", lo, lo);
    if (wide)
    {
        println("    NOT R%d, R%d", lo + 1, lo + 1);
        println("    JC .Lpositive_%d", c);
        println("    INC R%d", lo + 1);
    }
    println(".Lpositive_%d:", c);
}

// R11 and R15 survive unsigned division. Quotient truncates toward zero;
// the remainder has the sign of the dividend.
static void emit_signed_division(bool wide)
{
    println(".rt_sdiv%d:", wide ? 32 : 16);
    println("    MOV R15, R%d", wide ? 3 : 1);
    println("    XOR R11, R15, R%d", wide ? 1 : 0);
    negate_if_negative(15, wide ? 2 : 1, wide);
    negate_if_negative(wide ? 1 : 0, 0, wide);
    call_runtime(wide ? "udiv32" : "udiv16");
    negate_if_negative(11, 0, wide);
    negate_if_negative(15, 4, wide);
    println("    RET");
}

static void emit_mul16(void)
{
    // Multiply: R1 * R0 → R0. Clobbers R2, R3, R13, R14.
    println(".rt_mul16:");
    println("    LOAD R2, #0");
    println("    LOAD R3, #16");
    println(".rt_mul16_loop:");
    println("    LOAD R13, #1");
    println("    AND R13, R0, R13");
    println("    LOAD R14, #0");
    println("    CMP R13, R14");
    println("    JE .rt_mul16_skip");
    println("    ADD R2, R2, R1");
    println(".rt_mul16_skip:");
    println("    LOAD R13, #1");
    println("    SHR R0, R0, R13");
    println("    SHL R1, R1, R13");
    println("    DEC R3");
    println("    JZ .rt_mul16_done");
    println("    JMP .rt_mul16_loop");
    println(".rt_mul16_done:");
    println("    MOV R0, R2");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_udiv16(void)
{
    println(".rt_udiv16:");
    println("    LOAD R4, #0");
    println("    LOAD R3, #16");
    println("    LOAD R13, #15");
    println("    LOAD R14, #1");
    println(".rt_udiv16_loop:");
    println("    SHR R2, R1, R13");
    println("    SHL R1, R1, R14");
    println("    SHL R4, R4, R14");
    println("    OR R4, R4, R2");
    println("    CMP R4, R0");
    println("    JL .rt_udiv16_next");
    println("    SUB R4, R4, R0");
    println("    INC R1");
    println(".rt_udiv16_next:");
    println("    DEC R3");
    println("    JZ .rt_udiv16_done");
    println("    JMP .rt_udiv16_loop");
    println(".rt_udiv16_done:");
    println("    MOV R0, R1");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_sar16(void)
{
    println(".rt_sar16:");
    println("    LOAD R13, #32768");
    println("    AND R13, R1, R13");
    println("    MOV R3, R0");
    println("    SHR R0, R1, R0");
    println("    LOAD R14, #0");
    println("    CMP R13, R14");
    println("    JE .rt_sar16_done");
    println("    LOAD R2, #16");
    println("    SUB R2, R2, R3");
    println("    LOAD R14, #0xFFFF");
    println("    SHL R14, R14, R2");
    println("    OR R0, R0, R14");
    println(".rt_sar16_done:");
    println("    RET");
    fputc('\n', output_file);
}

// R2:R3 is the left operand, R0:R1 the right operand and result.
static void emit_neg32(void)
{
    // Negate: -(R0:R1) → R0:R1.
    println(".rt_neg32:");
    println("    NOT R0, R0");
    println("    NOT R1, R1");
    println("    LOAD R13, #1");
    println("    ADD R0, R0, R13"); // ~lo + 1
    println("    LOAD R13, #0");
    println("    CMP R0, R13"); // if lo==0, carry propagates into hi
    println("    JNE .rt_neg32_done");
    println("    INC R1");
    println(".rt_neg32_done:");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_add32(void)
{
    println(".rt_add32:");
    println("    ADD R0, R2, R0"); // lo = lhs_lo + rhs_lo
    println("    ADD R1, R3, R1"); // hi = lhs_hi + rhs_hi (no carry yet)
    println("    CMP R0, R2");     // carry if lo_result < lhs_lo (unsigned)
    println("    JG .rt_add32_done");
    println("    JE .rt_add32_done");
    println("    INC R1"); // propagate carry
    println(".rt_add32_done:");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_sub32(void)
{
    println(".rt_sub32:");
    println("    MOV R13, R0");    // save rhs_lo for borrow check
    println("    SUB R0, R2, R0"); // lo = lhs_lo - rhs_lo
    println("    SUB R1, R3, R1"); // hi = lhs_hi - rhs_hi
    println("    CMP R2, R13");    // borrow if lhs_lo < rhs_lo (unsigned)
    println("    JG .rt_sub32_done");
    println("    JE .rt_sub32_done");
    println("    DEC R1");
    println(".rt_sub32_done:");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_mul32(void)
{
    // Uses R4:R5=accumulator, R6=loop counter, R7=temp.
    println(".rt_mul32:");
    println("    LOAD R4, #0");
    println("    LOAD R5, #0");
    println("    LOAD R6, #32");
    println(".rt_mul32_loop:");
    println("    LOAD R13, #1");
    println("    AND R7, R0, R13"); // test bit 0 of rhs_lo (b)
    println("    LOAD R14, #0");
    println("    CMP R7, R14");
    println("    JE .rt_mul32_skip");
    println("    ADD R4, R4, R2"); // accum_lo += a_lo
    println("    ADD R5, R5, R3"); // accum_hi += a_hi
    println("    CMP R4, R2");     // carry check
    println("    JG .rt_mul32_skip");
    println("    JE .rt_mul32_skip");
    println("    INC R5");
    println(".rt_mul32_skip:");
    // shift a (R2:R3) left 1, carrying bit 15 of R2 into bit 0 of R3
    println("    LOAD R13, #15");
    println("    SHR R7, R2, R13"); // R7 = bit 15 of a_lo
    println("    LOAD R13, #1");
    println("    SHL R2, R2, R13");
    println("    SHL R3, R3, R13");
    println("    OR R3, R3, R7"); // insert carry from lo into hi
    // shift b (R0:R1) right 1 logical, carrying bit 0 of R1 into bit 15 of R0
    println("    AND R7, R1, R13"); // R7 = bit 0 of b_hi (R13 still 1)
    println("    SHR R0, R0, R13"); // b_lo >>= 1
    println("    SHR R1, R1, R13"); // b_hi >>= 1
    println("    LOAD R13, #15");
    println("    SHL R7, R7, R13"); // R7 <<= 15 (→ bit 15)
    println("    OR R0, R0, R7");   // insert into b_lo MSB
    println("    DEC R6");
    println("    JZ .rt_mul32_done");
    println("    JMP .rt_mul32_loop");
    println(".rt_mul32_done:");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_udiv32(void)
{
    // Binary long-division, 32 iterations. Uses R4-R8.
    println(".rt_udiv32:");
    println("    LOAD R4, #0");  // rem_lo
    println("    LOAD R5, #0");  // rem_hi
    println("    LOAD R6, #0");  // quot_lo
    println("    LOAD R7, #0");  // quot_hi
    println("    LOAD R8, #32"); // bit counter
    println(".rt_udiv32_loop:");
    // capture MSB of dividend_hi (bit 31 of R2:R3)
    println("    LOAD R13, #15");
    println("    SHR R9, R3, R13"); // R9 = bit 15 of R3 (MSB of hi)
    // shift dividend R2:R3 left 1
    println("    LOAD R13, #32768");
    println("    AND R10, R2, R13"); // R10 = MSB of dividend_lo
    println("    LOAD R13, #1");
    println("    SHL R2, R2, R13");
    println("    SHL R3, R3, R13");
    println("    LOAD R13, #0");
    println("    CMP R10, R13");
    println("    JE .rt_udiv32_no_dc");
    println("    LOAD R13, #1");
    println("    OR R3, R3, R13"); // carry lo MSB into hi
    println(".rt_udiv32_no_dc:");
    // shift remainder R4:R5 left 1, insert bit from dividend MSB
    println("    LOAD R13, #32768");
    println("    AND R10, R4, R13"); // MSB of rem_lo
    println("    LOAD R13, #1");
    println("    SHL R4, R4, R13");
    println("    SHL R5, R5, R13");
    println("    LOAD R13, #0");
    println("    CMP R10, R13");
    println("    JE .rt_udiv32_no_rc");
    println("    LOAD R13, #1");
    println("    OR R5, R5, R13");
    println(".rt_udiv32_no_rc:");
    println("    LOAD R13, #0");
    println("    CMP R9, R13"); // insert dividend bit into rem_lo bit 0
    println("    JE .rt_udiv32_no_db");
    println("    LOAD R13, #1");
    println("    OR R4, R4, R13");
    println(".rt_udiv32_no_db:");
    // shift quotient R6:R7 left 1
    println("    LOAD R13, #32768");
    println("    AND R10, R6, R13");
    println("    LOAD R13, #1");
    println("    SHL R6, R6, R13");
    println("    SHL R7, R7, R13");
    println("    LOAD R13, #0");
    println("    CMP R10, R13");
    println("    JE .rt_udiv32_no_qc");
    println("    LOAD R13, #1");
    println("    OR R7, R7, R13");
    println(".rt_udiv32_no_qc:");
    // compare remainder >= divisor (R4:R5 >= R0:R1)
    println("    CMP R5, R1"); // compare hi
    println("    JL .rt_udiv32_no_sub");
    println("    JG .rt_udiv32_sub");
    println("    CMP R4, R0"); // hi equal: compare lo
    println("    JL .rt_udiv32_no_sub");
    println(".rt_udiv32_sub:");
    // remainder -= divisor; set quotient bit 0
    println("    MOV R13, R4"); // save rem_lo
    println("    SUB R4, R4, R0");
    println("    SUB R5, R5, R1");
    println("    CMP R13, R0"); // borrow if original rem_lo < div_lo
    println("    JG .rt_udiv32_no_borrow");
    println("    JE .rt_udiv32_no_borrow");
    println("    DEC R5");
    println(".rt_udiv32_no_borrow:");
    println("    LOAD R13, #1");
    println("    OR R6, R6, R13"); // set bit 0 of quotient
    println(".rt_udiv32_no_sub:");
    println("    DEC R8");
    println("    JZ .rt_udiv32_done");
    println("    JMP .rt_udiv32_loop");
    println(".rt_udiv32_done:");
    println("    MOV R0, R6");
    println("    MOV R1, R7");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_shl32(void)
{
    // Uses R4:R5=working copy, R6=temp.
    println(".rt_shl32:");
    println("    MOV R4, R2");
    println("    MOV R5, R3");
    println(".rt_shl32_loop:");
    println("    LOAD R13, #0");
    println("    CMP R0, R13");
    println("    JE .rt_shl32_done");
    println("    LOAD R13, #15");
    println("    SHR R6, R4, R13"); // R6 = bit 15 of lo (carry)
    println("    LOAD R13, #1");
    println("    SHL R4, R4, R13");
    println("    SHL R5, R5, R13");
    println("    OR R5, R5, R6"); // carry lo MSB into hi bit 0
    println("    DEC R0");
    println("    JMP .rt_shl32_loop");
    println(".rt_shl32_done:");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_shr32(void)
{
    println(".rt_shr32:");
    println("    MOV R4, R2");
    println("    MOV R5, R3");
    println(".rt_shr32_loop:");
    println("    LOAD R13, #0");
    println("    CMP R0, R13");
    println("    JE .rt_shr32_done");
    println("    LOAD R13, #1");
    println("    AND R6, R5, R13"); // R6 = bit 0 of hi
    println("    SHR R4, R4, R13");
    println("    SHR R5, R5, R13");
    println("    LOAD R13, #15");
    println("    SHL R6, R6, R13"); // R6 <<= 15
    println("    OR R4, R4, R6");   // insert hi bit 0 into lo bit 15
    println("    DEC R0");
    println("    JMP .rt_shr32_loop");
    println(".rt_shr32_done:");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    fputc('\n', output_file);
}

static void emit_sar32(void)
{
    println(".rt_sar32:");
    println("    MOV R4, R2");
    println("    MOV R5, R3");
    println("    LOAD R13, #32768");
    println("    AND R6, R5, R13"); // R6 = sign bit (0 or 0x8000)
    println(".rt_sar32_loop:");
    println("    LOAD R13, #0");
    println("    CMP R0, R13");
    println("    JE .rt_sar32_done");
    println("    LOAD R13, #1");
    println("    AND R7, R5, R13"); // bit 0 of hi
    println("    SHR R4, R4, R13");
    println("    SHR R5, R5, R13");
    println("    OR R5, R5, R6"); // restore sign bit in hi
    println("    LOAD R13, #15");
    println("    SHL R7, R7, R13");
    println("    OR R4, R4, R7"); // hi bit 0 → lo bit 15
    println("    DEC R0");
    println("    JMP .rt_sar32_loop");
    println(".rt_sar32_done:");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    fputc('\n', output_file);
}

static HashMap runtime;

static void call_runtime(char* name)
{
    hashmap_put(&runtime, name, name);
    println("    CALL .rt_%s", name);
}

static void emit_runtime_routines(void)
{
    // Signed division also requests the corresponding unsigned routine.
    if (hashmap_get(&runtime, "sdiv16"))
        emit_signed_division(false);
    if (hashmap_get(&runtime, "sdiv32"))
        emit_signed_division(true);
    static const struct
    {
        char* name;
        void (*emit)(void);
    } routines[] = {
        {"icall", emit_icall},
        {"mul16", emit_mul16},
        {"udiv16", emit_udiv16},
        {"sar16", emit_sar16},
        {"neg32", emit_neg32},
        {"add32", emit_add32},
        {"sub32", emit_sub32},
        {"mul32", emit_mul32},
        {"udiv32", emit_udiv32},
        {"shl32", emit_shl32},
        {"shr32", emit_shr32},
        {"sar32", emit_sar32},
    };
    for (int i = 0; i < sizeof(routines) / sizeof(*routines); i++)
        if (hashmap_get(&runtime, routines[i].name))
            routines[i].emit();
}

// Hardware saves only PC. Encode flags as operands for CMP and ADD, since
// there is no instruction to read or write a status register.
static void interrupt_entry(void)
{
    int c = count();
    for (int i = 0; i < 16; i++)
        println("    PUSH R%d", i);
    println("    PUSH A");
    println("    LOAD R0, #0");
    println("    JL .Lflags_%d", c);
    println("    LOAD R0, #1");
    println("    JE .Lflags_%d", c);
    println("    LOAD R0, #2");
    println(".Lflags_%d:", c);
    println("    LOAD R1, #65535");
    println("    LOAD R2, #1");
    println("    JC .Lcarry_%d", c);
    println("    LOAD R1, #0");
    println("    LOAD R2, #0");
    println(".Lcarry_%d:", c);
    println("    JZ .Lzero_flag_%d", c);
    println("    INC R2");
    println(".Lzero_flag_%d:", c);
    println("    PUSH R0");
    println("    PUSH R1");
    println("    PUSH R2");
}

static void interrupt_exit(void)
{
    println("    POP R2");
    println("    POP R1");
    println("    POP R0");
    println("    LOAD R3, #1");
    println("    CMP R0, R3");
    println("    ADD R3, R1, R2");
    println("    POP A");
    for (int i = 15; i >= 0; i--)
        println("    POP R%d", i);
    println("    RETI");
}

static void emit_function(Obj* fn)
{
    current_fn = fn;
    assign_lvar_offsets(fn);

    println(".cc_%s:", fn->name);
    if (fn->is_interrupt)
        interrupt_entry();

    // Prologue: save frame pointer and establish new frame.
    println("    PUSH R12");
    println("    MOV R12, SP");
    int used = 0;
    for (Obj* v = fn->params; v; v = v->next)
    {
        int reg = used;
        if (!in_registers(v->ty, &used))
            continue;
        if (is_long_ty(v->ty))
            println("    PUSH R%d", reg + 1);
        println("    PUSH R%d", reg);
    }
    if (fn->stack_size > used)
    {
        println("    LOAD R13, #%d", fn->stack_size - used);
        println("    SUB SP, SP, R13");
    }

    if (fn->va_area)
    {
        address(fn->va_area, 13);
        println("    LOAD R14, #%d", fn->va_offset);
        println("    ADD R14, R12, R14");
        println("    STORE R13, R14");
    }

    // Function body.
    depth = 0;
    gen_stmt(fn->body);
    assert(depth == 0);
    if (!strcmp(fn->name, "main"))
        println("    LOAD R0, #0");

    // Epilogue: restore frame and return.
    println(".Lreturn_%s:", fn->name);
    println("    MOV SP, R12");
    println("    POP R12");
    if (fn->is_interrupt)
        interrupt_exit();
    else
        println("    RET");
    fputc('\n', output_file);
}

static bool fixed_placement(Obj* v)
{
    return !strncmp(v->name, "__place_", 8) || !strcmp(v->name, "__virt16_default_font");
}

static void check_placements(Obj* prog)
{
    for (Obj* v = prog; v; v = v->next)
    {
        if (v->is_function || !v->is_definition || !fixed_placement(v))
            continue;
        int end = v->offset + v->ty->size;
        if (v->offset < code_words)
            error("fixed placement overlaps code: %s", v->name);
        if (end > layout.io_page_base && (v->offset < layout.io_page_base || v->init_data))
            error("fixed placement overlaps I/O page: %s", v->name);
        for (Obj* other = prog; other; other = other->next)
        {
            if (other == v || other->is_function || !other->is_definition)
                continue;
            if (other->offset < end && other->offset + other->ty->size > v->offset)
                error("overlapping globals: %s and %s", v->name, other->name);
        }
    }
}

static void emit_data(Obj* prog)
{
    for (Obj* var = prog; var; var = var->next)
    {
        if (var->is_function)
            continue;
        if (!var->is_definition)
            continue;
        if (var->ty->size <= 0)
            continue;

        if (!var->init_data)
            continue;
        Relocation* rel = var->rel;
        println(".PLACE 0x%04X [", var->offset);
        for (int i = 0; i < var->ty->size; i++)
        {
            char* sep = i + 1 < var->ty->size ? "," : "";
            if (!rel || rel->offset != i)
            {
                println("0x%04X%s", var->init_data[i], sep);
                continue;
            }
            char* name = *rel->label;
            Obj* def = definition(name);
            if (!def && strncmp(name, ".L", 2))
                error("undefined symbol in initializer: %s", name);
            if (def && !def->is_function)
            {
                println("0x%04X%s", (uint16_t)(def->offset + rel->addend), sep);
            }
            else
            {
                if (rel->addend)
                    error("unsupported code address offset: %s", name);
                println("%s%s%s", def ? ".cc_" : "", name, sep);
            }
            rel = rel->next;
        }
        fprintf(output_file, "]\n");
    }
}

static int config_address(char* name, int fallback, int size)
{
    long value = config_macro_value(name, fallback);
    if (value < 0 || value > 0x10000 - size)
        error("invalid %s", name);
    return value;
}

static bool ranges_overlap(int first, int first_size, int second, int second_size)
{
    return first < second + second_size && second < first + first_size;
}

static void configure_layout(void)
{
    layout.globals_base = config_address("VIRT16_GLOBALS_BASE", 0x4000, 1);
    layout.stack_top = config_address("VIRT16_STACK_TOP", 0xff00, 1);
    layout.io_page_base = config_address("VIRT16_IO_PAGE_BASE", 0xff00, 0);
    if (layout.stack_top > layout.io_page_base || layout.stack_top < 0x100 ||
        layout.globals_base > layout.stack_top - 0x100)
        error("invalid globals or stack layout");
    layout.graphics = config_address("VIRT16_GRAPHICS_BASE", 0x3000, 1024);
    layout.console = config_address("VIRT16_CONSOLE_BASE", 0x2900, 256);
    layout.font = config_address("VIRT16_FONT_BASE", 0x3100, 384);
    if (layout.graphics + 1024 > layout.io_page_base || layout.console + 256 > layout.io_page_base ||
        layout.font + 384 > layout.io_page_base)
        error("video buffer overlaps I/O page");
    if (ranges_overlap(layout.console, 256, layout.graphics, 1024) ||
        ranges_overlap(layout.console, 256, layout.font, 384) ||
        (ranges_overlap(layout.graphics, 1024, layout.font, 384) &&
         (layout.graphics != 0x3000 || layout.font != 0x3100)))
        error("video buffers overlap");
    for (int i = 0; i < REG_COUNT; i++)
    {
        int reg = layout.regs[i] = config_address(register_names[i], 0xff00 + i, 1);
        if (ranges_overlap(reg, 1, layout.graphics, 1024) || ranges_overlap(reg, 1, layout.console, 256) ||
            ranges_overlap(reg, 1, layout.font, 384))
            error("%s overlaps a video buffer", register_names[i]);
    }
}

static int skip_peripherals(int addr, int size, int align)
{
    int bases[] = {layout.graphics, layout.console, layout.font};
    int sizes[] = {1024, 256, 384};
    int previous;
    do
    {
        previous = addr;
        for (int i = 0; i < 3; i++)
            if (addr < bases[i] + sizes[i] && addr + size > bases[i])
                addr = align_to(bases[i] + sizes[i], align);
        for (int i = 0; i < REG_COUNT; i++)
            if (addr <= layout.regs[i] && addr + size > layout.regs[i])
                addr = align_to(layout.regs[i] + 1, align);
    } while (addr != previous);
    return addr;
}

void codegen(Obj* prog, FILE* out)
{
    output_file = out;
    globals = prog;
    Obj* entry = definition("main");
    if (!entry || !entry->is_function || entry->is_interrupt)
        error("expected a main function");
    if (record_type(entry->ty->return_ty) || entry->ty->is_variadic)
        error("unsupported main signature");

    configure_layout();
    int addr = layout.globals_base;
    data_end = addr;
    int bases[] = {layout.graphics, layout.console, layout.font};
    int sizes[] = {1024, 256, 384};
    for (int i = 0; i < 3; i++)
    {
        if (bases[i] < layout.stack_top && bases[i] + sizes[i] > layout.stack_top)
            error("video buffer overlaps stack top");
        if (bases[i] < layout.stack_top)
            data_end = MAX(data_end, bases[i] + sizes[i]);
    }
    for (int i = 0; i < REG_COUNT; i++)
        if (layout.regs[i] < layout.stack_top)
            data_end = MAX(data_end, layout.regs[i] + 1);
    for (Obj* var = prog; var; var = var->next)
    {
        if (var->is_function || !var->is_definition)
            continue;
        int size = var->ty->size;
        if (!strcmp(var->name, "__virt16_default_font"))
        {
            var->offset = layout.font;
        }
        else if (!strncmp(var->name, "__place_", 8))
        {
            char* end;
            long fixed = strtol(var->name + 8, &end, 16);
            if (end - var->name != 12 || strncmp(end, "__", 2) || fixed < 0 || fixed > 0xffff || size < 0 ||
                size > 0x10000 - fixed)
                error("invalid fixed placement: %s", var->name);
            var->offset = fixed;
            if (fixed < layout.stack_top)
            {
                if (fixed + size > layout.stack_top)
                    error("fixed placement overlaps stack top: %s", var->name);
                data_end = MAX(data_end, fixed + size);
            }
        }
        else
        {
            addr = align_to(addr, var->align ? var->align : 1);
            if (size < 0 || size > layout.stack_top - 0x100 - addr)
                error("global data does not fit in memory: %s", var->name);
            addr = skip_peripherals(addr, size, var->align ? var->align : 1);
            if (size > layout.stack_top - 0x100 - addr)
                error("global data does not fit in memory: %s", var->name);
            var->offset = addr;
            addr += size;
            data_end = MAX(data_end, addr);
        }
    }

    // Reset initializes the VM's default video registers.
    println(".main:");
    println("    LOAD SP, #0x%04X", layout.stack_top);
    if (layout.graphics != 0x3000 || layout.console != 0x2900 || layout.font != 0x3100 ||
        layout.regs[DISP_REG] != 0xff00 || layout.regs[CON_REG] != 0xff09 || layout.regs[FONT_REG] != 0xff0a)
    {
        println("    LOAD R0, #0x%04X", layout.regs[DISP_REG]);
        println("    LOAD R1, #0x%04X", layout.graphics);
        println("    STORE R0, R1");
        println("    LOAD R0, #0x%04X", layout.regs[CON_REG]);
        println("    LOAD R1, #0x%04X", layout.console);
        println("    STORE R0, R1");
        println("    LOAD R0, #0x%04X", layout.regs[FONT_REG]);
        println("    LOAD R1, #0x%04X", layout.font);
        println("    STORE R0, R1");
    }
    println("    LOAD R0, #0");
    println("    LOAD R1, #0");
    println("    CMP R0, R1");
    println("    CALL .cc_main");
    println("    HLT");
    fputc('\n', output_file);

    for (Obj* fn = prog; fn; fn = fn->next)
    {
        if (fn->is_function && fn->is_definition && fn->is_live)
            emit_function(fn);
    }
    emit_runtime_routines();
    int code_limit = MIN(layout.globals_base, MIN(layout.graphics, MIN(layout.console, layout.font)));
    for (int i = 0; i < REG_COUNT; i++)
        code_limit = MIN(code_limit, layout.regs[i]);
    if (code_words > code_limit)
        error("code overlaps reserved memory: %d words, maximum %d", code_words, code_limit);
    check_placements(prog);
    emit_data(prog);
}
