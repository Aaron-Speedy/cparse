// Operators and methods for structs, in plain C syntax:
//
//     typedef struct { double x, y; } vec;
//     vec vec_add(vec a, vec b);
//     vec vec_mul(vec a, double k);
//     double vec_dot(vec a, vec b);
//     void vec_scale(vec *v, double k);
//
//     vec c = a + b * 2;      // vec_add(a, vec_mul(b, 2))
//     double d = a.dot(b);    // vec_dot(a, b)
//     c.scale(0.5);           // vec_scale(&c, 0.5)
//
// An operator whose left operand is a struct T calls T_add, T_sub,
// T_mul, T_div, T_mod, T_eq, T_ne, T_lt, T_le, T_gt, T_ge (or T_neg for
// unary minus) when such a function exists; a += b becomes a = a + b. A
// call of a member T does not have calls T_name with the struct (or its
// address, if the function takes a pointer) first. The results have the
// functions' types, so a + b + c and a.norm() * 2 work.
//
// There is no new syntax here: these are C expressions that compile to
// nothing useful, rewritten by a pass over every node that looks at
// their types.
//     cc -o operators examples/operators.c
//     ./operators file.c -o out.c      translate a file
//     make CC="./operators cc"         or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"

// The name a struct type goes by: its tag, or else its typedef.
static cp_str structname(cp_rewriter *rw, cp_type *t)
{
    cp_type *s = cp_strip(t);
    if (!cp_typeis(s, CP_IS_RECORD)) return (cp_str){0};
    return s->name.len ? s->name : cp_rwfmt(rw, "%T", s);
}

// The function T_op, if it is declared.
static cp_sym *method(cp_rewriter *rw, cp_type *t, char const *op)
{
    cp_str name = structname(rw, t);
    if (!name.len) return 0;
    cp_sym *f = cp_findsym(cp_rwunit(rw), cp_rwfmt(rw, "%S_%s", name, op));
    return f && f->kind == CP_SYM_FUNC ? f : 0;
}

static char const *opname(int op)
{
    switch (op) {
    case CP_PLUS: case CP_ADDEQ: return "add";
    case CP_MINUS: case CP_SUBEQ: return "sub";
    case CP_STAR: case CP_MULEQ: return "mul";
    case CP_SLASH: case CP_DIVEQ: return "div";
    case CP_PERCENT: case CP_MODEQ: return "mod";
    case CP_EQ: return "eq";
    case CP_NE: return "ne";
    case CP_LT: return "lt";
    case CP_LE: return "le";
    case CP_GT: return "gt";
    case CP_GE: return "ge";
    }
    return 0;
}

static void rewrite(cp_rewriter *rw, cp_node *n, void *ctx)
{
    (void)ctx;
    cp_sym *f = 0;
    if (n->kind == CP_E_BINARY && n->a && opname(n->op)) {
        if ((f = method(rw, n->a->ty, opname(n->op)))) {
            cp_replace(rw, n, "%S(%N, %N)", f->name, n->a, n->b);
        }
    } else if (n->kind == CP_E_ASSIGN && n->op != CP_ASSIGN && n->a && opname(n->op)) {
        if ((f = method(rw, n->a->ty, opname(n->op)))) {
            cp_replace(rw, n, "%N = %S(%N, %N)", n->a, f->name, n->a, n->b);
            f = 0;  // the assignment's type is a's
        }
    } else if (n->kind == CP_E_UNARY && n->op == CP_MINUS && n->a) {
        if ((f = method(rw, n->a->ty, "neg"))) cp_replace(rw, n, "%S(%N)", f->name, n->a);
    } else if (n->kind == CP_E_CALL && n->a && n->a->kind == CP_E_MEMBER && !n->a->ref) {
        // a method: a member the struct does not have
        cp_node *m = n->a, *obj = m->a;
        cp_type *t = m->op == CP_ARROW ? cp_target(obj->ty) : obj->ty;
        char name[64];
        if (m->text.len >= (ptrdiff_t)sizeof(name)) return;
        for (ptrdiff_t i = 0; i < m->text.len; i++) name[i] = m->text.data[i];
        name[m->text.len] = 0;
        if (!(f = method(rw, t, name))) return;
        int byptr = f->ty && f->ty->nargs > 0 && cp_typeis(f->ty->args[0], CP_IS_POINTER);
        char const *self = m->op == CP_ARROW ? (byptr ? "" : "*") : (byptr ? "&" : "");
        cp_str args = {0};
        for (cp_node *a = n->list; a; a = a->next) args = cp_rwfmt(rw, "%S, %N", args, a);
        cp_replace(rw, n, "%S(%s%N%S)", f->name, self, obj, args);
    }
    // inner nodes come first, so give the outer ones a type to go by
    if (f && f->ty && f->ty->base) n->ty = f->ty->base;
}

static cp_ext exts[] = {
    {.where = CP_X_NODE, .rewrite = rewrite},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 1);
}
