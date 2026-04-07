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

static bool is_long_ty(Type *ty) {
    return ty && ty->kind == TY_LONG;
}

static void push(void) {
    println("    PUSH R0");
    depth++;
}

static void pop(const char *reg) {
    println("    POP %s", reg);
    depth--;
}

// Push a 32-bit value (R0=lo, R1=hi) onto the stack. Lo ends up on top.
static void push32(void) {
    println("    PUSH R1");  // hi first (deeper)
    println("    PUSH R0");  // lo on top
    depth += 2;
}

// Pop a 32-bit value: lo from top into `lo`, hi from below into `hi`.
static void pop32(const char *lo, const char *hi) {
    println("    POP %s", lo);
    println("    POP %s", hi);
    depth -= 2;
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

// Load the value at the address held in R0 into R0 (or R0:R1 for 32-bit long).
static void load(Type *ty) {
    switch (ty->kind) {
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
        println("    ADD R13, R0, R13");  // R13 = addr + 1
        println("    LOAD R1, R13");      // R1 = hi word
        println("    LOAD R0, R0");       // R0 = lo word
        return;
    default:
        println("    LOAD R0, R0");
        return;
    }
}

// Store R0 (or R0:R1 for 32-bit long) into the address on the top of the stack. Pops the address.
static void store(Type *ty) {
    if (ty->kind == TY_LONG) {
        // 32-bit store: R0=lo, R1=hi. Pop dest addr into R2.
        pop("R2");
        println("    STORE R2, R0");      // mem[dest] = lo
        println("    LOAD R13, #1");
        println("    ADD R13, R2, R13");  // R13 = dest + 1
        println("    STORE R13, R1");     // mem[dest+1] = hi
        return;
    }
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
        if (is_long_ty(node->ty)) {
            println("    CALL .rt_neg32");
        } else {
            println("    LOAD R13, #0x0000");
            println("    SUB R0, R13, R0");
        }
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
            // For a long source, OR the hi word into lo to check non-zero.
            if (is_long_ty(node->lhs->ty))
                println("    OR R0, R0, R1");
            println("    LOAD R13, #0x0000");
            println("    CMP R0, R13");
            println("    LOAD R0, #0");
            println("    JE .Lcast_false_%d", c);
            println("    LOAD R0, #1");
            println(".Lcast_false_%d:", c);
        } else if (is_long_ty(node->ty) && !is_long_ty(node->lhs->ty)) {
            // Widen 16-bit value in R0 to 32-bit R0:R1.
            int c = count();
            if (node->ty->is_unsigned || node->lhs->ty->is_unsigned) {
                println("    LOAD R1, #0");  // zero-extend
            } else {
                // Sign-extend: if R0 >= 0x8000, R1=0xFFFF, else R1=0.
                println("    LOAD R1, #0");
                println("    LOAD R13, #32768");
                println("    CMP R0, R13");
                println("    JL .Lsext32_%d", c);  // R0 < 32768: positive
                println("    LOAD R1, #0xFFFF");
                println(".Lsext32_%d:", c);
            }
        } else if (!is_long_ty(node->ty) && is_long_ty(node->lhs->ty)) {
            // Truncate 32-bit R0:R1 to 16-bit R0 — R1 discarded, R0 is already lo word.
        }
        // long→long or same-size casts: no extra work needed.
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
        if (is_long_ty(node->ty))
            println("    NOT R1, R1");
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

        // Collect args, compute per-arg slot sizes (long=2, others=1) and starts.
        int nargs = 0;
        for (Node *arg = node->args; arg; arg = arg->next) nargs++;
        Node **args     = calloc(nargs, sizeof(Node *));
        int  *ns        = calloc(nargs, sizeof(int));   // slot count per arg
        int  *ss        = calloc(nargs, sizeof(int));   // slot start per arg
        int ai = 0, cur = 0;
        for (Node *arg = node->args; arg; arg = arg->next) {
            args[ai] = arg;
            ns[ai]   = is_long_ty(arg->ty) ? 2 : 1;
            ss[ai]   = cur;
            cur += ns[ai];
            ai++;
        }
        int total_slots = cur;

        // reg_slots: largest prefix of args (by slot count) that fits in ARG_REG_MAX.
        // Never split a long arg across the reg/stack boundary.
        int reg_slots = 0;
        for (int i = 0; i < nargs; i++) {
            if (reg_slots + ns[i] <= ARG_REG_MAX)
                reg_slots += ns[i];
            else
                break;
        }
        int stack_slots = total_slots - reg_slots;

        // Push stack args in REVERSE order (highest-slotted arg first → lands deepest).
        // For a long stack arg: push HI (slot s+1) first, then LO (slot s), so LO ends
        // up at the lower R12+k offset (closer to CALL's return addr) as required.
        for (int i = nargs - 1; i >= 0; i--) {
            if (ss[i] < reg_slots) break;  // reached reg args; done
            gen_expr(args[i]);
            if (ns[i] == 2) {
                println("    PUSH R1");  // hi first (goes deeper)
                push();                  // lo second (closer to CALL)
            } else {
                push();
            }
        }

        // Push register args in ORDER (lowest-slotted first → ends up deepest on stack).
        // For a long reg arg: push LO (slot s) first, then HI (slot s+1), so HI is on
        // top and pops into argregs[s+1] in the reverse-pop pass.
        for (int i = 0; i < nargs; i++) {
            if (ss[i] >= reg_slots) break;  // reached stack args
            gen_expr(args[i]);
            if (ns[i] == 2) {
                push();                  // lo first (deeper)
                println("    PUSH R1");  // hi on top
                depth++;
            } else {
                push();
            }
        }

        // Pop register slots into R0..R(reg_slots-1) in reverse (top → lowest index).
        for (int s = reg_slots - 1; s >= 0; s--)
            pop(argregs[s]);

        println("    CALL .cc_%s", node->lhs->var->name);

        if (stack_slots > 0) {
            println("    LOAD R13, #%d", stack_slots);
            println("    ADD SP, SP, R13");
            depth -= stack_slots;
        }

        free(args); free(ns); free(ss);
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

    bool op_is_long = is_long_ty(node->lhs->ty);

    if (op_is_long) {
        // 32-bit binary op: lhs→R0:R1, push both; rhs→R0:R1; pop lhs into R2:R3.
        // After: R0=rhs_lo, R1=rhs_hi, R2=lhs_lo, R3=lhs_hi.
        gen_expr(node->lhs);
        push32();
        gen_expr(node->rhs);
        pop32("R2", "R3");
    } else {
        // 16-bit binary op: lhs→R0, push; rhs→R0; pop lhs into R1.
        gen_expr(node->lhs);
        push();
        gen_expr(node->rhs);
        pop("R1");
    }

    switch (node->kind) {
    case ND_ADD:
        if (op_is_long)
            println("    CALL .rt_add32");
        else
            println("    ADD R0, R1, R0");
        return;
    case ND_SUB:
        if (op_is_long)
            println("    CALL .rt_sub32");
        else
            println("    SUB R0, R1, R0");
        return;
    case ND_MUL:
        if (op_is_long)
            println("    CALL .rt_mul32");
        else
            println("    CALL .rt_mul16");
        return;
    case ND_DIV:
        if (op_is_long)
            println("    CALL .rt_udiv32");
        else
            println("    CALL .rt_udiv16");
        return;
    case ND_MOD:
        if (op_is_long)
            println("    CALL .rt_umod32");
        else
            println("    CALL .rt_umod16");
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
            println("    CALL .rt_shl32");  // R2:R3 shifted left by R0 → R0:R1
        else
            println("    SHL R0, R1, R0");
        return;
    case ND_SHR:
        if (op_is_long) {
            if (node->lhs->ty->is_unsigned)
                println("    CALL .rt_shr32");
            else
                println("    CALL .rt_sar32");
        } else {
            if (node->lhs->ty->is_unsigned)
                println("    SHR R0, R1, R0");
            else
                println("    CALL .rt_sar16");
        }
        return;
    case ND_EQ: {
        int c = count();
        if (op_is_long) {
            // Equal if both lo and hi match.
            println("    CMP R2, R0");
            println("    JNE .Lcmp_ne_%d", c);
            println("    CMP R3, R1");
            println("    LOAD R0, #1");
            println("    JE .Lcmp_end_%d", c);
            println(".Lcmp_ne_%d:", c);
            println("    LOAD R0, #0");
        } else {
            println("    CMP R1, R0");
            println("    LOAD R0, #0");
            println("    JNE .Lcmp_end_%d", c);
            println("    LOAD R0, #1");
        }
        println(".Lcmp_end_%d:", c);
        return;
    }
    case ND_NE: {
        int c = count();
        if (op_is_long) {
            println("    CMP R2, R0");
            println("    JNE .Lcmp_ne_%d", c);
            println("    CMP R3, R1");
            println("    LOAD R0, #0");
            println("    JE .Lcmp_end_%d", c);
            println(".Lcmp_ne_%d:", c);
            println("    LOAD R0, #1");
        } else {
            println("    CMP R1, R0");
            println("    LOAD R0, #1");
            println("    JNE .Lcmp_end_%d", c);
            println("    LOAD R0, #0");
        }
        println(".Lcmp_end_%d:", c);
        return;
    }
    case ND_LT: {
        if (op_is_long) {
            if (node->lhs->ty->is_unsigned)
                println("    CALL .rt_ucmp32_lt");  // R2:R3 < R0:R1? → R0
            else
                println("    CALL .rt_scmp32_lt");
        } else {
            // 16-bit: R1 < R0? JL fires when R1 < R0 (unsigned CMP).
            int c = count();
            println("    CMP R1, R0");
            println("    LOAD R0, #1");
            println("    JL .Lcmp_end_%d", c);
            println("    LOAD R0, #0");
            println(".Lcmp_end_%d:", c);
        }
        return;
    }
    case ND_LE: {
        if (op_is_long) {
            if (node->lhs->ty->is_unsigned)
                println("    CALL .rt_ucmp32_le");
            else
                println("    CALL .rt_scmp32_le");
        } else {
            int c = count();
            println("    CMP R1, R0");
            println("    LOAD R0, #1");
            println("    JL .Lcmp_end_%d", c);
            println("    JE .Lcmp_end_%d", c);
            println("    LOAD R0, #0");
            println(".Lcmp_end_%d:", c);
        }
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

    // Signed arithmetic right shift: R1 >> R0 → R0. Clobbers R2, R3, R13, R14.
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
    println("");

    // ── 32-bit runtime routines ───────────────────────────────────────────────
    // Convention: R2=lhs_lo, R3=lhs_hi, R0=rhs_lo, R1=rhs_hi → result R0:R1.
    // Unary ops (neg32) take R0:R1 and return R0:R1.
    // Clobbers: R13, R14, R15 (scratch); R4-R8 for longer routines.

    // Negate: -(R0:R1) → R0:R1.
    println(".rt_neg32:");
    println("    NOT R0, R0");
    println("    NOT R1, R1");
    println("    LOAD R13, #1");
    println("    ADD R0, R0, R13");   // ~lo + 1
    println("    LOAD R13, #0");
    println("    CMP R0, R13");       // if lo==0, carry propagates into hi
    println("    JNE .rt_neg32_done");
    println("    INC R1");
    println(".rt_neg32_done:");
    println("    RET");
    println("");

    // Add: R2:R3 + R0:R1 → R0:R1.
    println(".rt_add32:");
    println("    ADD R0, R2, R0");    // lo = lhs_lo + rhs_lo
    println("    ADD R1, R3, R1");    // hi = lhs_hi + rhs_hi (no carry yet)
    println("    CMP R0, R2");        // carry if lo_result < lhs_lo (unsigned)
    println("    JG .rt_add32_done");
    println("    JE .rt_add32_done");
    println("    INC R1");            // propagate carry
    println(".rt_add32_done:");
    println("    RET");
    println("");

    // Subtract: R2:R3 - R0:R1 → R0:R1.
    println(".rt_sub32:");
    println("    MOV R13, R0");       // save rhs_lo for borrow check
    println("    SUB R0, R2, R0");    // lo = lhs_lo - rhs_lo
    println("    SUB R1, R3, R1");    // hi = lhs_hi - rhs_hi
    println("    CMP R2, R13");       // borrow if lhs_lo < rhs_lo (unsigned)
    println("    JG .rt_sub32_done");
    println("    JE .rt_sub32_done");
    println("    DEC R1");
    println(".rt_sub32_done:");
    println("    RET");
    println("");

    // Multiply: R2:R3 * R0:R1 → R0:R1. Shift-and-add, 32 iterations.
    // Uses R4:R5=accumulator, R6=loop counter, R7=temp.
    println(".rt_mul32:");
    println("    LOAD R4, #0");
    println("    LOAD R5, #0");
    println("    LOAD R6, #32");
    println(".rt_mul32_loop:");
    println("    LOAD R13, #1");
    println("    AND R7, R0, R13");     // test bit 0 of rhs_lo (b)
    println("    LOAD R14, #0");
    println("    CMP R7, R14");
    println("    JE .rt_mul32_skip");
    println("    ADD R4, R4, R2");      // accum_lo += a_lo
    println("    ADD R5, R5, R3");      // accum_hi += a_hi
    println("    CMP R4, R2");          // carry check
    println("    JG .rt_mul32_skip");
    println("    JE .rt_mul32_skip");
    println("    INC R5");
    println(".rt_mul32_skip:");
    // shift a (R2:R3) left 1, carrying bit 15 of R2 into bit 0 of R3
    println("    LOAD R13, #15");
    println("    SHR R7, R2, R13");     // R7 = bit 15 of a_lo
    println("    LOAD R13, #1");
    println("    SHL R2, R2, R13");
    println("    SHL R3, R3, R13");
    println("    OR R3, R3, R7");       // insert carry from lo into hi
    // shift b (R0:R1) right 1 logical, carrying bit 0 of R1 into bit 15 of R0
    println("    AND R7, R1, R13");     // R7 = bit 0 of b_hi (R13 still 1)
    println("    SHR R0, R0, R13");     // b_lo >>= 1
    println("    SHR R1, R1, R13");     // b_hi >>= 1
    println("    LOAD R13, #15");
    println("    SHL R7, R7, R13");     // R7 <<= 15 (→ bit 15)
    println("    OR R0, R0, R7");       // insert into b_lo MSB
    println("    DEC R6");
    println("    JZ .rt_mul32_done");
    println("    JMP .rt_mul32_loop");
    println(".rt_mul32_done:");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    println("");

    // Unsigned divide: R2:R3 / R0:R1 → R0:R1, remainder → R4:R5.
    // Binary long-division, 32 iterations. Uses R4-R8.
    println(".rt_udiv32:");
    println("    LOAD R4, #0");     // rem_lo
    println("    LOAD R5, #0");     // rem_hi
    println("    LOAD R6, #0");     // quot_lo
    println("    LOAD R7, #0");     // quot_hi
    println("    LOAD R8, #32");    // bit counter
    println(".rt_udiv32_loop:");
    // capture MSB of dividend_hi (bit 31 of R2:R3)
    println("    LOAD R13, #15");
    println("    SHR R9, R3, R13");    // R9 = bit 15 of R3 (MSB of hi)
    // shift dividend R2:R3 left 1
    println("    LOAD R13, #32768");
    println("    AND R10, R2, R13");   // R10 = MSB of dividend_lo
    println("    LOAD R13, #1");
    println("    SHL R2, R2, R13");
    println("    SHL R3, R3, R13");
    println("    LOAD R13, #0");
    println("    CMP R10, R13");
    println("    JE .rt_udiv32_no_dc");
    println("    LOAD R13, #1");
    println("    OR R3, R3, R13");    // carry lo MSB into hi
    println(".rt_udiv32_no_dc:");
    // shift remainder R4:R5 left 1, insert bit from dividend MSB
    println("    LOAD R13, #32768");
    println("    AND R10, R4, R13");  // MSB of rem_lo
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
    println("    CMP R9, R13");       // insert dividend bit into rem_lo bit 0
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
    println("    CMP R5, R1");        // compare hi
    println("    JL .rt_udiv32_no_sub");
    println("    JG .rt_udiv32_sub");
    println("    CMP R4, R0");        // hi equal: compare lo
    println("    JL .rt_udiv32_no_sub");
    println(".rt_udiv32_sub:");
    // remainder -= divisor; set quotient bit 0
    println("    MOV R13, R4");       // save rem_lo
    println("    SUB R4, R4, R0");
    println("    SUB R5, R5, R1");
    println("    CMP R13, R0");       // borrow if original rem_lo < div_lo
    println("    JG .rt_udiv32_no_borrow");
    println("    JE .rt_udiv32_no_borrow");
    println("    DEC R5");
    println(".rt_udiv32_no_borrow:");
    println("    LOAD R13, #1");
    println("    OR R6, R6, R13");    // set bit 0 of quotient
    println(".rt_udiv32_no_sub:");
    println("    DEC R8");
    println("    JZ .rt_udiv32_done");
    println("    JMP .rt_udiv32_loop");
    println(".rt_udiv32_done:");
    println("    MOV R0, R6");
    println("    MOV R1, R7");
    println("    RET");
    println("");

    // Unsigned modulo: R2:R3 %% R0:R1 → R0:R1 (remainder from division).
    println(".rt_umod32:");
    println("    CALL .rt_udiv32");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    println("");

    // Shift left 32: R2:R3 << R0 → R0:R1. 1-bit iterative.
    // Uses R4:R5=working copy, R6=temp.
    println(".rt_shl32:");
    println("    MOV R4, R2");
    println("    MOV R5, R3");
    println(".rt_shl32_loop:");
    println("    LOAD R13, #0");
    println("    CMP R0, R13");
    println("    JE .rt_shl32_done");
    println("    LOAD R13, #15");
    println("    SHR R6, R4, R13");   // R6 = bit 15 of lo (carry)
    println("    LOAD R13, #1");
    println("    SHL R4, R4, R13");
    println("    SHL R5, R5, R13");
    println("    OR R5, R5, R6");     // carry lo MSB into hi bit 0
    println("    DEC R0");
    println("    JMP .rt_shl32_loop");
    println(".rt_shl32_done:");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    println("");

    // Logical shift right 32: R2:R3 >> R0 → R0:R1.
    println(".rt_shr32:");
    println("    MOV R4, R2");
    println("    MOV R5, R3");
    println(".rt_shr32_loop:");
    println("    LOAD R13, #0");
    println("    CMP R0, R13");
    println("    JE .rt_shr32_done");
    println("    LOAD R13, #1");
    println("    AND R6, R5, R13");   // R6 = bit 0 of hi
    println("    SHR R4, R4, R13");
    println("    SHR R5, R5, R13");
    println("    LOAD R13, #15");
    println("    SHL R6, R6, R13");   // R6 <<= 15
    println("    OR R4, R4, R6");     // insert hi bit 0 into lo bit 15
    println("    DEC R0");
    println("    JMP .rt_shr32_loop");
    println(".rt_shr32_done:");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    println("");

    // Arithmetic shift right 32: R2:R3 >> R0 → R0:R1. Preserves sign of R3.
    println(".rt_sar32:");
    println("    MOV R4, R2");
    println("    MOV R5, R3");
    println("    LOAD R13, #32768");
    println("    AND R6, R5, R13");   // R6 = sign bit (0 or 0x8000)
    println(".rt_sar32_loop:");
    println("    LOAD R13, #0");
    println("    CMP R0, R13");
    println("    JE .rt_sar32_done");
    println("    LOAD R13, #1");
    println("    AND R7, R5, R13");   // bit 0 of hi
    println("    SHR R4, R4, R13");
    println("    SHR R5, R5, R13");
    println("    OR R5, R5, R6");     // restore sign bit in hi
    println("    LOAD R13, #15");
    println("    SHL R7, R7, R13");
    println("    OR R4, R4, R7");     // hi bit 0 → lo bit 15
    println("    DEC R0");
    println("    JMP .rt_sar32_loop");
    println(".rt_sar32_done:");
    println("    MOV R0, R4");
    println("    MOV R1, R5");
    println("    RET");
    println("");

    // Unsigned 32-bit LT: R2:R3 < R0:R1 (unsigned) → R0 = 1 or 0.
    println(".rt_ucmp32_lt:");
    println("    CMP R3, R1");
    println("    JL .rt_ucmp32_lt_true");
    println("    JG .rt_ucmp32_lt_false");
    println("    CMP R2, R0");
    println("    JL .rt_ucmp32_lt_true");
    println("    JMP .rt_ucmp32_lt_false");
    println(".rt_ucmp32_lt_true:");
    println("    LOAD R0, #1");
    println("    RET");
    println(".rt_ucmp32_lt_false:");
    println("    LOAD R0, #0");
    println("    RET");
    println("");

    // Unsigned 32-bit LE: R2:R3 <= R0:R1 → R0 = 1 or 0.
    println(".rt_ucmp32_le:");
    println("    CMP R3, R1");
    println("    JL .rt_ucmp32_le_true");
    println("    JG .rt_ucmp32_le_false");
    println("    CMP R2, R0");
    println("    JL .rt_ucmp32_le_true");
    println("    JE .rt_ucmp32_le_true");
    println("    JMP .rt_ucmp32_le_false");
    println(".rt_ucmp32_le_true:");
    println("    LOAD R0, #1");
    println("    RET");
    println(".rt_ucmp32_le_false:");
    println("    LOAD R0, #0");
    println("    RET");
    println("");

    // Signed 32-bit LT: R2:R3 < R0:R1 (signed) → R0 = 1 or 0.
    // Compare high words first using sign-bit check, then fall through to unsigned lo compare.
    println(".rt_scmp32_lt:");
    println("    LOAD R13, #32768");
    println("    AND R14, R3, R13");   // sign bit of lhs_hi
    println("    AND R13, R1, R13");   // sign bit of rhs_hi
    println("    CMP R14, R13");
    println("    JNE .rt_scmp32_lt_diff");
    // same sign: unsigned hi comparison is valid
    println("    CMP R3, R1");
    println("    JL .rt_scmp32_lt_true");
    println("    JG .rt_scmp32_lt_false");
    println("    CMP R2, R0");
    println("    JL .rt_scmp32_lt_true");
    println("    JMP .rt_scmp32_lt_false");
    println(".rt_scmp32_lt_diff:");
    println("    LOAD R15, #0");
    println("    CMP R14, R15");       // is lhs_hi negative?
    println("    JE .rt_scmp32_lt_false");  // lhs >= 0, rhs < 0 → lhs > rhs
    println("    JMP .rt_scmp32_lt_true");  // lhs < 0, rhs >= 0 → lhs < rhs
    println(".rt_scmp32_lt_true:");
    println("    LOAD R0, #1");
    println("    RET");
    println(".rt_scmp32_lt_false:");
    println("    LOAD R0, #0");
    println("    RET");
    println("");

    // Signed 32-bit LE: R2:R3 <= R0:R1 (signed) → R0 = 1 or 0.
    println(".rt_scmp32_le:");
    println("    LOAD R13, #32768");
    println("    AND R14, R3, R13");
    println("    AND R13, R1, R13");
    println("    CMP R14, R13");
    println("    JNE .rt_scmp32_le_diff");
    println("    CMP R3, R1");
    println("    JL .rt_scmp32_le_true");
    println("    JG .rt_scmp32_le_false");
    println("    CMP R2, R0");
    println("    JL .rt_scmp32_le_true");
    println("    JE .rt_scmp32_le_true");
    println("    JMP .rt_scmp32_le_false");
    println(".rt_scmp32_le_diff:");
    println("    LOAD R15, #0");
    println("    CMP R14, R15");
    println("    JE .rt_scmp32_le_false");
    println("    JMP .rt_scmp32_le_true");
    println(".rt_scmp32_le_true:");
    println("    LOAD R0, #1");
    println("    RET");
    println(".rt_scmp32_le_false:");
    println("    LOAD R0, #0");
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
    // Each int/pointer param occupies 1 register slot; each long param occupies 2.
    // Slots 0..ARG_REG_MAX-1 arrive in R0..R3; slots ARG_REG_MAX+ on the stack at
    // memory[R12 + 2 + k] where k = slot - ARG_REG_MAX.
    int slot = 0;
    for (Obj *var = fn->params; var; var = var->next) {
        int abs_off = -(var->offset);
        // Address of lo word of this param's local slot.
        println("    LOAD R13, #%d", abs_off);
        println("    SUB R13, R12, R13");

        if (is_long_ty(var->ty)) {
            // lo word
            if (slot < ARG_REG_MAX)
                println("    STORE R13, %s", argregs[slot]);
            else {
                int frame_off = 2 + (slot - ARG_REG_MAX);
                println("    LOAD R14, #%d", frame_off);
                println("    ADD R14, R12, R14");
                println("    LOAD R14, R14");
                println("    STORE R13, R14");
            }
            slot++;
            // hi word (at local addr + 1)
            println("    LOAD R14, #%d", abs_off - 1);
            println("    SUB R14, R12, R14");
            if (slot < ARG_REG_MAX)
                println("    STORE R14, %s", argregs[slot]);
            else {
                int frame_off = 2 + (slot - ARG_REG_MAX);
                println("    LOAD R15, #%d", frame_off);
                println("    ADD R15, R12, R15");
                println("    LOAD R15, R15");
                println("    STORE R14, R15");
            }
            slot++;
        } else {
            if (slot < ARG_REG_MAX)
                println("    STORE R13, %s", argregs[slot]);
            else {
                int frame_off = 2 + (slot - ARG_REG_MAX);
                println("    LOAD R14, #%d", frame_off);
                println("    ADD R14, R12, R14");
                println("    LOAD R14, R14");
                println("    STORE R13, R14");
            }
            slot++;
        }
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
