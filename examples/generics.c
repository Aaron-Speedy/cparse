// Generic functions for C. A translator built on cparse's extensions:
//
//     generic(T) T max(T a, T b) { return a > b ? a : b; }
//     generic(T) void swap(T *a, T *b) { T t = *a; *a = *b; *b = t; }
//     ...
//     printf("%d %g\n", max(1, 2), max(x, 2.5));   // T from the arguments
//     swap(&p, &q);
//     long n = max<long>(i, j);                      // or given
//
// Each use becomes a call of max_int, max_double, ..., defined once just
// before the first function that needs it. The types are inferred by
// matching the parameters' declared types against the arguments': T a
// with an int gives int, T *a with a double * gives double.
//     cc -o generics examples/generics.c
//     ./generics file.c -o out.c       translate a file
//     make CC="./generics cc"          or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"
#include <string.h>

typedef struct instance instance;
struct instance {
    instance *next;
    cp_str    name;
};

typedef struct {
    cp_node  *def;    // the generic(...) declaration
    cp_ext    use;    // its uses: "max <types>" or "max(args)"
    instance *done;   // instances defined so far
} generic;

static int same(cp_str a, cp_str b)
{
    return a.len == b.len && !memcmp(a.data, b.data, a.len);
}

// Match a parameter's declared type against an argument's type, binding
// the type parameters it mentions (as C text).
static void unify(cp_rewriter *rw, cp_type *param, cp_type *arg, cp_node *names, cp_str *bound)
{
    if (!param || !arg) return;
    if (param->kind == CP_T_NAME) {
        int i = 0;
        for (cp_node *t = names; t; t = t->next, i++) {
            if (!same(t->text, param->name) || bound[i].len) continue;
            if (cp_typeis(arg, CP_IS_ARRAY)) bound[i] = cp_rwfmt(rw, "%T *", cp_target(arg));
            else bound[i] = cp_rwfmt(rw, "%T", arg->unqual ? arg->unqual : arg);
        }
    } else if ((param->kind == CP_T_POINTER || param->kind == CP_T_ARRAY) &&
               (cp_typeis(arg, CP_IS_POINTER) || cp_typeis(arg, CP_IS_ARRAY))) {
        unify(rw, param->base, cp_target(arg), names, bound);
    }
}

// A type as part of a name: "unsigned long *" gives "unsigned_long_p".
static cp_str mangle(cp_rewriter *rw, cp_str type)
{
    cp_str r = cp_rwfmt(rw, "%S", type);
    char *out = r.data;
    for (ptrdiff_t i = 0; i < type.len; i++) {
        char c = type.data[i];
        if (c == '*') *out++ = 'p';
        else if (c == ' ' && i+1 < type.len && type.data[i+1] == '*') continue;
        else if ((c|32) >= 'a' && (c|32) <= 'z') *out++ = c;
        else if ((c >= '0' && c <= '9') || c == '_') *out++ = c;
        else if (out > r.data && out[-1] != '_') *out++ = '_';
    }
    r.len = out - r.data;
    return r;
}

// max<int> becomes max_int, max(1, 2) becomes max_int(1, 2), and the
// first use defines max_int.
static void use(cp_rewriter *rw, cp_node *self, void *ctx)
{
    generic *g = ctx;
    cp_node *params = cp_arg(g->def, 1);  // T, ...
    cp_node *def = cp_arg(g->def, 2);     // the function
    int n = 0;
    for (cp_node *t = params; t; t = t->next) n++;
    cp_str *types = cp_rwalloc(rw, (ptrdiff_t)sizeof(cp_str) * (n + 1));
    if (cp_arg(self, 1)) {
        int i = 0;
        for (cp_node *t = cp_arg(self, 1); t; t = t->next, i++) {
            if (i < n) types[i] = cp_rwtext(rw, t);
        }
        if (i != n) {
            cp_rwerror(rw, self, "%S takes %d types", self->text, n);
            return;
        }
    } else {
        // inferred: each parameter against its argument
        cp_node *p = def->list->type->params;
        for (cp_node *a = cp_arg(self, 2); p && a; p = p->next, a = a->next) {
            if (p->list) unify(rw, p->list->type, a->ty, params, types);
        }
        int i = 0;
        for (cp_node *t = params; t; t = t->next, i++) {
            if (!types[i].len) {
                cp_rwerror(rw, self, "cannot infer %S in this call of %S; write %S<...>(...)",
                           t->text, self->text, self->text);
                return;
            }
        }
    }
    cp_str name = self->text;
    for (int i = 0; i < n; i++) name = cp_rwfmt(rw, "%S_%S", name, mangle(rw, types[i]));
    if (cp_arg(self, 1)) cp_replace(rw, self, "%S", name);
    else cp_replace(rw, self, "%S($2)", name);

    for (instance *i = g->done; i; i = i->next) {
        if (i->name.len == name.len && !memcmp(i->name.data, name.data, name.len)) return;
    }
    instance *made = cp_rwalloc(rw, sizeof(*made));
    made->name = name;
    made->next = g->done;
    g->done = made;

    cp_str text = cp_rwtext(rw, def);
    int k = 0;
    for (cp_node *p = params; p; p = p->next, k++) text = cp_rwsubst(rw, text, p->text, types[k]);
    text = cp_rwsubst(rw, text, self->text, name);
    cp_insertbefore(rw, cp_toplevel(self), "%L%S\n", def, text);
}

// After "generic(T) T max(...) {...}", max<...> and max(...) are
// expressions: one pattern, two alternatives.
static void define(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *def = cp_arg(self, 2);
    cp_node *d = def->kind == CP_D_FUNC ? def->list : 0;
    if (!d) cp_xerror(x, "generic: expected a function definition");
    generic *g = cp_xalloc(x, sizeof(*g));
    g->def = self;
    g->use.where = CP_X_EXPR;
    g->use.syntax = cp_xfmt(x, "%S $[ < $types > $| ( $exprs ) $]", d->text);
    g->use.rewrite = use;
    g->use.ctx = g;
    cp_xdefine(x, &g->use);
}

static cp_ext exts[] = {
    // translated to nothing: the instances replace it
    {.where = CP_X_DECL, .syntax = "generic($newtypes) $decl", .parse = define},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 1);
}
