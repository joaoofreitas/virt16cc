#include "chibicc.h"

// Virt16 calling convention
//   R0        : first arg / return value
//   R1        : second arg / lhs in binary ops
//   R2, R3    : third and fourth args
//   R12       : frame pointer (callee-saved by convention)
//   R13-R15   : scratch temporaries (caller-clobbered)
//   SP        : stack pointer
//
// Args 0–3 are passed in R0–R3. Args 4+ are passed on the stack (caller-cleanup).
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

static FILE *output_file;
static int depth;
static Obj *current_fn;

typedef struct GlobalVar GlobalVar;
struct GlobalVar {
    GlobalVar *next;
    Obj *obj;
    int addr;
};

static GlobalVar *globals_head;
static int next_global_addr;

static const char *argregs[ARG_REG_MAX] = {"R0", "R1", "R2", "R3"};

static void gen_expr(Node *node);
static void gen_stmt(Node *node);

__attribute__((format(printf, 1, 2)))
static void println(char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(output_file, fmt, ap);
    va_end(ap);
    fprintf(output_file, "\n");
}

static int count(void) {
    static int i = 1;
    return i++;
}

int align_to(int n, int align) {
    return (n + align - 1) / align * align;
}

static void push(void) {
    println("    PUSH R0");
    depth++;
}

static void pop(const char *reg) {
    println("    POP %s", reg);
    depth--;
}

// Register a global variable and return its assigned memory address.
//
// Variables named __place_XXXX__suffix are placed at fixed address 0xXXXX
// (hex digits after "__place_"). This lets C code in headers control placement,
// e.g. static int __place_3100__font[384] = {...} lands at 0x3100.
static int register_global(Obj *var) {
    for (GlobalVar *g = globals_head; g; g = g->next)
        if (g->obj == var)
            return g->addr;
    GlobalVar *g = calloc(1, sizeof(GlobalVar));
    g->obj = var;
    if (var->name && strncmp(var->name, "__place_", 8) == 0) {
        g->addr = (int)strtol(var->name + 8, NULL, 16);
    } else {
        g->addr = next_global_addr;
        next_global_addr += var->ty->size > 0 ? var->ty->size : 1;
    }
    g->next = globals_head;
    globals_head = g;
    return g->addr;
}

// Emit the address of node into R0.
static void gen_addr(Node *node) {
    switch (node->kind) {
    case ND_VAR:
        if (node->var->ty->kind == TY_VLA) {
            // VLA: the local slot holds the allocated address.
            int abs_off = -(node->var->offset);
            println("    LOAD R13, #%d", abs_off);
            println("    SUB R0, R12, R13");
            println("    LOAD R0, R0");
            return;
        }
        if (node->var->is_local) {
            int abs_off = -(node->var->offset);
            println("    LOAD R13, #%d", abs_off);
            println("    SUB R0, R12, R13");
            return;
        }
        println("    LOAD R0, #0x%04X", (unsigned)register_global(node->var));
        return;
    case ND_DEREF:
        gen_expr(node->lhs);
        return;
    case ND_COMMA:
        gen_expr(node->lhs);
        gen_addr(node->rhs);
        return;
    case ND_MEMBER: {
        gen_addr(node->lhs);
        if (node->member->offset != 0) {
            println("    LOAD R13, #%d", node->member->offset);
            println("    ADD R0, R0, R13");
        }
        return;
    }
    case ND_FUNCALL:
    case ND_ASSIGN:
    case ND_COND:
        if (node->ty->kind == TY_STRUCT || node->ty->kind == TY_UNION) {
            gen_expr(node);
            return;
        }
        break;
    case ND_VLA_PTR: {
        int abs_off = -(node->var->offset);
        println("    LOAD R13, #%d", abs_off);
        println("    SUB R0, R12, R13");
        return;
    }
    default:
        break;
    }
    error_tok(node->tok, "not an lvalue");
}

// Load the value at the address held in R0 into R0.
static void load(Type *ty) {
    switch (ty->kind) {
    case TY_ARRAY:
    case TY_STRUCT:
    case TY_UNION:
    case TY_FUNC:
    case TY_VLA:
        // Aggregates: keep address in R0 rather than dereferencing.
        return;
    default:
        println("    LOAD R0, R0");
        return;
    }
}

// Store R0 into the address on the top of the stack. Pops the address.
static void store(Type *ty) {
    pop("R1");
    switch (ty->kind) {
    case TY_STRUCT:
    case TY_UNION:
        // Word-by-word copy from source address (R0) to dest address (R1).
        for (int i = 0; i < ty->size; i++) {
            if (i == 0) {
                println("    LOAD R13, R0");
                println("    STORE R1, R13");
            } else {
                println("    LOAD R14, #%d", i);
                println("    ADD R15, R0, R14");
                println("    LOAD R13, R15");
                println("    ADD R15, R1, R14");
                println("    STORE R15, R13");
            }
        }
        return;
    default:
        println("    STORE R1, R0");
        return;
    }
}

static void gen_expr(Node *node) {
    switch (node->kind) {
    case ND_NULL_EXPR:
        return;

    case ND_NUM:
        println("    LOAD R0, #%d", (int)(node->val & 0xFFFF));
        return;

    case ND_NEG:
        gen_expr(node->lhs);
        println("    LOAD R13, #0x0000");
        println("    SUB R0, R13, R0");
        return;

    case ND_VAR:
    case ND_MEMBER:
        gen_addr(node);
        load(node->ty);
        return;

    case ND_DEREF:
        gen_expr(node->lhs);
        load(node->ty);
        return;

    case ND_ADDR:
        gen_addr(node->lhs);
        return;

    case ND_ASSIGN:
        gen_addr(node->lhs);
        push();
        gen_expr(node->rhs);
        store(node->lhs->ty);
        return;

    case ND_STMT_EXPR:
        for (Node *n = node->body; n; n = n->next)
            gen_stmt(n);
        return;

    case ND_COMMA:
        gen_expr(node->lhs);
        gen_expr(node->rhs);
        return;

    case ND_CAST:
        gen_expr(node->lhs);
        if (node->ty->kind == TY_BOOL) {
            int c = count();
            println("    LOAD R13, #0x0000");
            println("    CMP R0, R13");
            println("    LOAD R0, #0");
            println("    JE .Lcast_false_%d", c);
            println("    LOAD R0, #1");
            println(".Lcast_false_%d:", c);
        }
        return;

    case ND_NOT: {
        gen_expr(node->lhs);
        int c = count();
        println("    LOAD R13, #0x0000");
        println("    CMP R0, R13");
        println("    LOAD R0, #1");
        println("    JE .Lnot_end_%d", c);
        println("    LOAD R0, #0");
        println(".Lnot_end_%d:", c);
        return;
    }

    case ND_BITNOT:
        gen_expr(node->lhs);
        println("    NOT R0, R0");
        return;

    case ND_LOGAND: {
        int c = count();
        gen_expr(node->lhs);
        println("    LOAD R13, #0");
        println("    CMP R0, R13");
        println("    JE .Lfalse_%d", c);
        gen_expr(node->rhs);
        println("    CMP R0, R13");
        println("    JE .Lfalse_%d", c);
        println("    LOAD R0, #1");
        println("    JMP .Llogand_end_%d", c);
        println(".Lfalse_%d:", c);
        println("    LOAD R0, #0");
        println(".Llogand_end_%d:", c);
        return;
    }

    case ND_LOGOR: {
        int c = count();
        gen_expr(node->lhs);
        println("    LOAD R13, #0");
        println("    CMP R0, R13");
        println("    JNE .Ltrue_%d", c);
        gen_expr(node->rhs);
        println("    CMP R0, R13");
        println("    JNE .Ltrue_%d", c);
        println("    LOAD R0, #0");
        println("    JMP .Llogor_end_%d", c);
        println(".Ltrue_%d:", c);
        println("    LOAD R0, #1");
        println(".Llogor_end_%d:", c);
        return;
    }

    case ND_COND: {
        int c = count();
        gen_expr(node->cond);
        println("    LOAD R13, #0");
        println("    CMP R0, R13");
        println("    JE .Lelse_%d", c);
        gen_expr(node->then);
        println("    JMP .Lcond_end_%d", c);
        println(".Lelse_%d:", c);
        gen_expr(node->els);
        println(".Lcond_end_%d:", c);
        return;
    }

    case ND_FUNCALL: {
        if (node->lhs->kind != ND_VAR)
            error_tok(node->tok, "indirect function calls not supported");

        // Collect args into an array so we can index them freely.
        int nargs = 0;
        for (Node *arg = node->args; arg; arg = arg->next)
            nargs++;
        Node **args = calloc(nargs, sizeof(Node *));
        int idx = 0;
        for (Node *arg = node->args; arg; arg = arg->next)
            args[idx++] = arg;

        int reg_args   = nargs < ARG_REG_MAX ? nargs : ARG_REG_MAX;
        int stack_args = nargs - reg_args;

        // Push stack args in REVERSE order (argN first) so that after CALL+prologue,
        // arg[ARG_REG_MAX] lands at memory[R12+2], arg[ARG_REG_MAX+1] at R12+3, etc.
        for (int i = nargs - 1; i >= ARG_REG_MAX; i--) {
            gen_expr(args[i]);
            push();
        }

        // Push register args left-to-right on top of the stack args.
        for (int i = 0; i < reg_args; i++) {
            gen_expr(args[i]);
            push();
        }

        // Pop register args into R0..R(reg_args-1) in reverse so R0 = first arg.
        for (int i = reg_args - 1; i >= 0; i--)
            pop(argregs[i]);

        println("    CALL .cc_%s", node->lhs->var->name);

        // Caller cleans up the stack args after the call. Uses R13 (scratch).
        if (stack_args > 0) {
            println("    LOAD R13, #%d", stack_args);
            println("    ADD SP, SP, R13");
            depth -= stack_args;
        }

        free(args);
        return;
    }

    case ND_LABEL_VAL:
        error_tok(node->tok, "labels-as-values not supported");
        return;

    case ND_CAS:
    case ND_EXCH:
        error_tok(node->tok, "atomic operations not supported");
        return;

    case ND_MEMZERO: {
        // ND_MEMZERO appears in expression context via ND_COMMA from lvar_initializer.
        int abs_off = -(node->var->offset);
        for (int i = 0; i < node->var->ty->size; i++) {
            int word_off = abs_off - i;
            println("    LOAD R13, #%d", word_off);
            println("    SUB R14, R12, R13");
            println("    LOAD R13, #0");
            println("    STORE R14, R13");
        }
        return;
    }

    default:
        break;
    }

    // Binary operations: evaluate lhs then rhs; R1 = lhs, R0 = rhs.
    gen_expr(node->lhs);
    push();
    gen_expr(node->rhs);
    pop("R1");

    switch (node->kind) {
    case ND_ADD:
        println("    ADD R0, R1, R0");
        return;
    case ND_SUB:
        println("    SUB R0, R1, R0");
        return;
    case ND_MUL:
        println("    CALL .rt_mul16");
        return;
    case ND_DIV:
        println("    CALL .rt_udiv16");
        return;
    case ND_MOD:
        println("    CALL .rt_umod16");
        return;
    case ND_BITAND:
        println("    AND R0, R1, R0");
        return;
    case ND_BITOR:
        println("    OR R0, R1, R0");
        return;
    case ND_BITXOR:
        println("    XOR R0, R1, R0");
        return;
    case ND_SHL:
        println("    SHL R0, R1, R0");
        return;
    case ND_SHR:
        println("    SHR R0, R1, R0");
        return;
    case ND_EQ: {
        int c = count();
        println("    CMP R1, R0");
        println("    LOAD R0, #0");
        println("    JNE .Lcmp_end_%d", c);
        println("    LOAD R0, #1");
        println(".Lcmp_end_%d:", c);
        return;
    }
    case ND_NE: {
        int c = count();
        println("    CMP R1, R0");
        println("    LOAD R0, #1");
        println("    JNE .Lcmp_end_%d", c);
        println("    LOAD R0, #0");
        println(".Lcmp_end_%d:", c);
        return;
    }
    case ND_LT: {
        // R1 < R0?  After CMP R1, R0: JL fires if l flag (R1 < R0).
        int c = count();
        println("    CMP R1, R0");
        println("    LOAD R0, #1");
        println("    JL .Lcmp_end_%d", c);
        println("    LOAD R0, #0");
        println(".Lcmp_end_%d:", c);
        return;
    }
    case ND_LE: {
        // R1 <= R0: true when l or e flag set.
        int c = count();
        println("    CMP R1, R0");
        println("    LOAD R0, #1");
        println("    JL .Lcmp_end_%d", c);
        println("    JE .Lcmp_end_%d", c);
        println("    LOAD R0, #0");
        println(".Lcmp_end_%d:", c);
        return;
    }
    default:
        error_tok(node->tok, "unsupported expression kind %d", node->kind);
    }
}

static void gen_stmt(Node *node) {
    switch (node->kind) {
    case ND_IF: {
        int c = count();
        gen_expr(node->cond);
        println("    LOAD R13, #0");
        println("    CMP R0, R13");
        println("    JE .Lelse_%d", c);
        gen_stmt(node->then);
        if (node->els) {
            println("    JMP .Lend_%d", c);
            println(".Lelse_%d:", c);
            gen_stmt(node->els);
            println(".Lend_%d:", c);
        } else {
            println(".Lelse_%d:", c);
        }
        return;
    }

    case ND_FOR: {
        int c = count();
        if (node->init)
            gen_stmt(node->init);
        println(".Lfor_begin_%d:", c);
        if (node->cond) {
            gen_expr(node->cond);
            println("    LOAD R13, #0");
            println("    CMP R0, R13");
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

    case ND_DO: {
        int c = count();
        println(".Ldo_begin_%d:", c);
        gen_stmt(node->then);
        println("%s:", node->cont_label);
        gen_expr(node->cond);
        println("    LOAD R13, #0");
        println("    CMP R0, R13");
        println("    JNE .Ldo_begin_%d", c);
        println("%s:", node->brk_label);
        return;
    }

    case ND_SWITCH: {
        gen_expr(node->cond);
        // Compare R0 against each case value.
        for (Node *n = node->case_next; n; n = n->case_next) {
            if (n->begin == n->end) {
                println("    LOAD R13, #%ld", n->begin & 0xFFFF);
                println("    CMP R0, R13");
                println("    JE %s", n->label);
            } else {
                // Range case (GNU extension): unroll as individual checks.
                for (long v = n->begin; v <= n->end; v++) {
                    println("    LOAD R13, #%ld", v & 0xFFFF);
                    println("    CMP R0, R13");
                    println("    JE %s", n->label);
                }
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
        for (Node *n = node->body; n; n = n->next)
            gen_stmt(n);
        return;

    case ND_GOTO:
        println("    JMP %s", node->unique_label);
        return;

    case ND_GOTO_EXPR:
        error_tok(node->tok, "computed goto not supported");
        return;

    case ND_LABEL:
        println("%s:", node->unique_label);
        gen_stmt(node->lhs);
        return;

    case ND_RETURN:
        if (node->lhs)
            gen_expr(node->lhs);
        println("    JMP .Lreturn_%s", current_fn->name);
        return;

    case ND_EXPR_STMT:
        gen_expr(node->lhs);
        return;

    case ND_MEMZERO: {
        // Zero-initialise a local variable's stack slot(s).
        int abs_off = -(node->var->offset);
        for (int i = 0; i < node->var->ty->size; i++) {
            int word_off = abs_off - i;
            println("    LOAD R13, #%d", word_off);
            println("    SUB R14, R12, R13");
            println("    LOAD R13, #0");
            println("    STORE R14, R13");
        }
        return;
    }

    case ND_ASM:
        println("    %s", node->asm_str);
        return;

    default:
        error_tok(node->tok, "invalid statement");
    }
}

static void assign_lvar_offsets(Obj *prog) {
    for (Obj *fn = prog; fn; fn = fn->next) {
        if (!fn->is_function)
            continue;
        int bottom = 0;
        for (Obj *var = fn->locals; var; var = var->next) {
            bottom += var->ty->size > 0 ? var->ty->size : 1;
            bottom = align_to(bottom, var->align > 0 ? var->align : 1);
            var->offset = -bottom;
        }
        fn->stack_size = bottom;
    }
}

static void emit_runtime_routines(void) {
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
    println("");

    // Unsigned divide: R1 / R0 → R0. Clobbers R2, R13.
    println(".rt_udiv16:");
    println("    LOAD R2, #0");
    println(".rt_udiv16_loop:");
    println("    CMP R1, R0");
    println("    JL .rt_udiv16_done");
    println("    SUB R1, R1, R0");
    println("    INC R2");
    println("    JMP .rt_udiv16_loop");
    println(".rt_udiv16_done:");
    println("    MOV R0, R2");
    println("    RET");
    println("");

    // Unsigned modulo: R1 % R0 → R0. Clobbers R13.
    println(".rt_umod16:");
    println(".rt_umod16_loop:");
    println("    CMP R1, R0");
    println("    JL .rt_umod16_done");
    println("    SUB R1, R1, R0");
    println("    JMP .rt_umod16_loop");
    println(".rt_umod16_done:");
    println("    MOV R0, R1");
    println("    RET");
    println("");
}

static void emit_function(Obj *fn) {
    if (!fn->is_definition)
        return;

    current_fn = fn;

    println(".cc_%s:", fn->name);

    // Prologue: save frame pointer and establish new frame.
    println("    PUSH R12");
    println("    MOV R12, SP");
    if (fn->stack_size > 0) {
        println("    LOAD R13, #%d", fn->stack_size);
        println("    SUB SP, SP, R13");
    }

    // Copy parameter values into their local stack slots.
    // Params 0..ARG_REG_MAX-1 arrive in R0..R3.
    // Params ARG_REG_MAX+ arrive on the stack: memory[R12 + 2 + (i - ARG_REG_MAX)].
    // R12+0 = saved R12, R12+1 = return address, R12+2 = first stack param.
    int i = 0;
    for (Obj *var = fn->params; var; var = var->next) {
        int abs_off = -(var->offset);
        println("    LOAD R13, #%d", abs_off);
        println("    SUB R13, R12, R13");   // R13 = address of local stack slot
        if (i < ARG_REG_MAX) {
            println("    STORE R13, %s", argregs[i]);
        } else {
            int frame_off = 2 + (i - ARG_REG_MAX);
            println("    LOAD R14, #%d", frame_off);
            println("    ADD R14, R12, R14");   // R14 = R12 + frame_off
            println("    LOAD R14, R14");       // R14 = memory[R14] = stack arg value
            println("    STORE R13, R14");      // write to local slot
        }
        i++;
    }

    // Function body.
    depth = 0;
    gen_stmt(fn->body);
    assert(depth == 0);

    // Epilogue: restore frame and return.
    println(".Lreturn_%s:", fn->name);
    println("    MOV SP, R12");
    println("    POP R12");
    println("    RET");
    println("");
}

static void emit_data(Obj *prog) {
    for (Obj *var = prog; var; var = var->next) {
        if (var->is_function)
            continue;
        if (!var->is_definition)
            continue;
        if (var->ty->size <= 0)
            continue;

        int addr = register_global(var);

        if (!var->init_data) {
            // BSS: VM memory is zeroed on reset, so no explicit initialisation
            // needed; just ensure the address is reserved.
            continue;
        }

        // Handle pointer relocations (e.g. global int *p = &x).
        if (var->rel) {
            // Only simple single-relocation globals are supported.
            if (var->rel->next)
                error_tok(var->tok, "complex global initialiser not supported");
            Relocation *rel = var->rel;
            // Find the referenced global's address.
            int ref_addr = -1;
            for (GlobalVar *g = globals_head; g; g = g->next) {
                if (g->obj->name && *rel->label &&
                    strcmp(g->obj->name, *rel->label) == 0) {
                    ref_addr = g->addr + (int)rel->addend;
                    break;
                }
            }
            if (ref_addr < 0)
                error_tok(var->tok, "unresolved relocation for '%s'", *rel->label);
            fprintf(output_file, ".PLACE 0x%04X [\n0x%04X\n]\n", addr, (unsigned)ref_addr);
            continue;
        }

        // Emit each initialised word as a 16-bit value.
        fprintf(output_file, ".PLACE 0x%04X [\n", addr);
        for (int i = 0; i < var->ty->size; i++) {
            unsigned int word = var->init_data_is_words
                ? ((uint16_t *)var->init_data)[i]
                : (unsigned char)var->init_data[i];
            if (i < var->ty->size - 1)
                fprintf(output_file, "0x%04X,\n", word);
            else
                fprintf(output_file, "0x%04X\n", word);
        }
        fprintf(output_file, "]\n");
    }
}

void codegen(Obj *prog, FILE *out) {
    output_file = out;
    globals_head = NULL;
    next_global_addr = 0x1000;

    assign_lvar_offsets(prog);

    // Pre-register all globals so their addresses are fixed before emitting code.
    for (Obj *var = prog; var; var = var->next) {
        if (!var->is_function && var->is_definition && var->ty->size > 0)
            register_global(var);
    }

    // VM entry point: initialise SP and DISP, call C main(), then halt.
    println(".main:");
    println("    LOAD SP, #0x2800");
    println("    LOAD DISP, #0x3000");
    println("    CALL .cc_main");
    println("    HLT");
    println("");

    emit_runtime_routines();

    // Compiled functions.
    for (Obj *fn = prog; fn; fn = fn->next) {
        if (fn->is_function)
            emit_function(fn);
    }

    // Global variable data placed after the code section.
    emit_data(prog);
}
