// Coroutines for C: functions that yield values one at a time and resume
// where they left off. A translator built on cparse's extensions:
//
//     coroutine int range(int from, int to, int step)
//     {
//         for (int i = from; i < to; i += step) yield i;
//     }
//
//     struct range r = {.from = 0, .to = 10, .step = 3};
//     int v;
//     while (range(&r, &v)) printf("%d\n", v);   // 0 3 6 9
//
// range becomes a struct holding its parameters and local variables,
// and a function that takes the struct and an output, returns 1 for each
// value it yields and 0 once it is done. The body runs as a switch, so
// yield is a return plus a case label to come back to (Duff's device, as
// in Simon Tatham's coroutines). A coroutine without a value is declared
// void and resumed with range(&r). Local variables with array types and
// switch statements inside a coroutine are not supported.
//     cc -o coroutine examples/coroutine.c
//     ./coroutine file.c -o out.c      translate a file
//     make CC="./coroutine cc"         or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"
#include <string.h>

static void corewrite(cp_rewriter *, cp_node *, void *);

// The coroutine a node is in, if any.
static cp_node *coroutine_of(cp_node *n)
{
    cp_node *f = cp_ancestor(n, CP_D_FUNC);
    cp_node *x = f ? cp_ancestor(f, CP_D_EXT) : 0;
    return x && x->ext->rewrite == corewrite ? f : 0;
}

static int inside(cp_node *n, cp_node *d)
{
    return n && n->tok >= d->tok && n->endtok <= d->endtok;
}

static void yieldparse(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)ctx;
    if (!cp_xpeek(x, ";")) cp_xmatch(x, self, "$expr");
    cp_xmatch(x, self, ";");
}

// yield v; returns v, and the next call continues after it
static void yieldrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *f = coroutine_of(self);
    if (!f) {
        cp_rwerror(rw, self, "yield outside a coroutine");
    } else if (cp_nargs(self) && cp_typeis(f->list->ty->base, CP_IS_VOID)) {
        cp_rwerror(rw, self, "yield with a value in a void coroutine");
    } else if (cp_nargs(self)) {
        cp_replace(rw, self, "{ *out_ = $1; co_->state_ = $#; return 1; case $#:; }");
    } else {
        cp_replace(rw, self, "{ co_->state_ = $#; return 1; case $#:; }");
    }
}

typedef struct {
    cp_rewriter *rw;
    cp_node     *body;
} context;

static int32_t returns(void *ctx, cp_node *n, cp_node *parent)
{
    (void)parent;
    context *c = ctx;
    if (n->kind == CP_S_RETURN) {
        if (n->a) cp_rwerror(c->rw, n, "a coroutine returns no value; use yield");
        cp_replace(c->rw, n, "{ co_->state_ = -1; return 0; }");
    }
    if (n->kind == CP_S_SWITCH) cp_rwerror(c->rw, n, "switch inside a coroutine");
    return 1;
}

static void corewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *def = cp_arg(self, 1);
    if (def->kind != CP_D_FUNC) {
        cp_rwerror(rw, self, "coroutine: expected a function definition");
        return;
    }
    cp_node *d = def->list;
    cp_type *ret = d->ty->base;
    cp_unit *u = cp_rwunit(rw);

    // every parameter and automatic variable becomes a member, named
    // apart where two blocks reuse a name
    cp_str fields = {0};
    int n = 0;
    cp_sym **seen = cp_rwalloc(rw, (ptrdiff_t)sizeof(cp_sym *) * (def->endtok - def->tok));
    for (cp_sym *s = u->syms; s; s = s->next) {
        if ((s->kind != CP_SYM_VAR && s->kind != CP_SYM_PARAM) || !inside(s->decl, def) ||
            (s->flags & CP_YF_STATICDUR)) {
            continue;
        }
        if (cp_typeis(s->ty, CP_IS_ARRAY) && s->kind == CP_SYM_VAR) {
            cp_rwerror(rw, s->decl, "array %S in a coroutine", s->name);
            continue;
        }
        int dup = 0;
        for (int i = 0; i < n; i++) {
            dup += seen[i]->name.len == s->name.len && !memcmp(seen[i]->name.data, s->name.data, s->name.len);
        }
        seen[n++] = s;
        cp_str field = dup ? cp_rwfmt(rw, "%S_%d", s->name, dup + 1) : s->name;
        fields = cp_rwfmt(rw, "%S    %D;\n", fields, s->ty, field);
        for (cp_symref *r = s->refs; r; r = r->next) {
            cp_replace(rw, r->node, "co_->%S", field);
        }
        // a declaration in the body becomes assignments
        cp_node *decl = s->decl->parent;
        if (s->kind == CP_SYM_VAR && decl && decl->kind == CP_D_DECL && inside(decl, def->a)) {
            cp_str init = {0};
            for (cp_node *x = decl->list; x; x = x->next) {
                if (!x->a) continue;
                if (x->a->kind == CP_E_INITLIST) {
                    init = cp_rwfmt(rw, "%S%sco_->%S = (%T)%N", init, init.len ? ", " : "", field, x->ty, x->a);
                } else {
                    init = cp_rwfmt(rw, "%S%sco_->%S = %N", init, init.len ? ", " : "", field, x->a);
                }
                if (x != s->decl) cp_rwerror(rw, x, "one variable per declaration in a coroutine");
            }
            cp_replace(rw, decl, "%S;", init);
        }
    }

    context c = {rw, def->a};
    cp_walk(def->a, returns, &c);

    cp_str out = cp_typeis(ret, CP_IS_VOID) ? cp_rwfmt(rw, "") : cp_rwfmt(rw, ", %D", ret, cp_rwfmt(rw, "*out_"));
    cp_replace(rw, self,
               "struct %S {\n    int state_;\n%S};\n%L"
               "int %S(struct %S *co_%S)\n{\n    switch (co_->state_) {\n    case 0:;\n    %N\n    }\n"
               "    co_->state_ = -1;\n    return 0;\n}",
               d->text, fields, def, d->text, d->text, out, def->a);
}

static cp_ext exts[] = {
    {.where = CP_X_DECL, .syntax = "coroutine $decl", .rewrite = corewrite},
    {.where = CP_X_STMT, .syntax = "yield", .parse = yieldparse, .rewrite = yieldrewrite},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 2);
}
