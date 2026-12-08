// Type inference for C:
//
//     let n = strlen(name) + 1;        // size_t n = ...
//     let first = &points[0];          // point *first = ...
//     infer half(double x) { return x / 2; }   // double half(double x)
//     let h = half(n);                 // double h = ...
//
// let declares a variable with the type of its initializer (arrays and
// functions decay to pointers, qualifiers go, as C23's auto does). infer,
// as a function's return type, becomes the type the function returns:
// the common type of its return statements, as the usual arithmetic
// conversions make it for numbers. The two compose: a let whose
// initializer calls an infer function waits for a later pass, after
// which the function's type is known, and so does an infer function
// that returns the result of another.
//     cc -o infer examples/infer.c
//     ./infer file.c -o out.c          translate a file
//     make CC="./infer cc"             or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"

// The type of a let: the initializer's, decayed and unqualified.
static void letparse(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_type *t = cp_arg(self, 2)->ty;
    if (cp_typeis(t, CP_IS_ARRAY)) t = cp_xpointer(x, cp_target(t));
    else if (cp_typeis(t, CP_IS_FUNC)) t = cp_xpointer(x, t);
    if (t && t->unqual) t = t->unqual;
    self->ty = t;
    cp_xdeclare(x, cp_arg(self, 1)->text, t, CP_SYM_VAR);
}

static void letrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    if (!self->ty || cp_typeis(self->ty, CP_IS_PENDING)) {
        cp_later(rw);  // not known yet: after the next pass
        return;
    }
    cp_replace(rw, self, "%D = $2;", self->ty, cp_arg(self, 1)->text);
}

// The common type of two return values: the wider number, else the first.
static cp_type *common(cp_type *a, cp_type *b)
{
    if (!a) return b;
    if (!b || !cp_typeis(a, CP_IS_ARITH) || !cp_typeis(b, CP_IS_ARITH)) return a;
    if (cp_typeis(a, CP_IS_FLOATING) != cp_typeis(b, CP_IS_FLOATING)) {
        return cp_typeis(a, CP_IS_FLOATING) ? a : b;
    }
    if (b->size > a->size || (b->size == a->size && cp_typeis(b, CP_IS_UNSIGNED))) return b;
    return a;
}

typedef struct {
    cp_type *type;
    int      pending, values;
} returns;

static int32_t visit(void *ctx, cp_node *n, cp_node *parent)
{
    (void)parent;
    returns *r = ctx;
    if (n->kind == CP_D_FUNC) return 0;  // a nested function's returns are its own
    if (n->kind != CP_S_RETURN || !n->a) return 1;
    r->values++;
    cp_type *t = n->a->ty;
    if (cp_typeis(t, CP_IS_PENDING)) r->pending++;
    else if (t) r->type = common(r->type, t->unqual ? t->unqual : t);
    return 1;
}

static void inferrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *f = self->parent;
    if (!f || f->kind != CP_D_FUNC) {
        cp_rwerror(rw, self, "infer is the return type of a function definition");
        return;
    }
    returns r = {0};
    cp_walk(f->a, visit, &r);
    if (!r.type && r.pending) {
        cp_later(rw);  // returns only what other inferred functions return
        return;
    }
    if (r.type && cp_typeis(r.type, CP_IS_ARRAY)) {
        cp_rwerror(rw, self, "a function cannot return an array");
        return;
    }
    if (!r.values) cp_replace(rw, self, "void");
    else if (!r.type) cp_rwerror(rw, self, "cannot tell what %S returns", f->list->text);
    else cp_replace(rw, self, "%T", r.type);
}

static cp_ext exts[] = {
    {.where = CP_X_DECL, .syntax = "let $name = $expr;", .parse = letparse, .rewrite = letrewrite},
    {.where = CP_X_TYPE, .syntax = "infer", .rewrite = inferrewrite},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 2);
}
