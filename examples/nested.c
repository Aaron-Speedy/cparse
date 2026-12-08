// Nested functions for C, with access to the enclosing function's
// variables. A translator built on cparse's extensions:
//
//     int count_matches(int *v, int n, int want)
//     {
//         int count = 0;
//         nested void check(int x) { if (x == want) count++; }
//         for (int i = 0; i < n; i++) check(v[i]);
//         return count;
//     }
//
// check becomes a static function before count_matches. It gets a
// pointer to a frame holding the addresses of the variables it uses, so
// it reads and changes them in place. Like GCC's nested functions, but in
// standard C: they are called while the enclosing function runs, and are
// not closures. A nested function may call itself, but not another
// nested function, and may only be called (not have its address taken).
//     cc -o nested examples/nested.c
//     ./nested file.c -o out.c         translate a file
//     make CC="./nested cc"            or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"

typedef struct {
    cp_rewriter *rw;
    cp_node     *def;      // the nested function
    cp_sym     **vars;     // the enclosing variables it uses
    int          nvars;
    cp_str       fields;   // the frame's members
    cp_str       init;     // and their initializers
} nested;

// Is n inside node d?
static int inside(cp_node *n, cp_node *d)
{
    return n && n->tok >= d->tok && n->endtok <= d->endtok;
}

// A use of a variable declared outside the nested function goes through
// the frame.
static int32_t capture(void *ctx, cp_node *n, cp_node *parent)
{
    (void)parent;
    nested *c = ctx;
    cp_sym *s = n->kind == CP_E_IDENT ? n->sym : 0;
    if (!s || (s->kind != CP_SYM_VAR && s->kind != CP_SYM_PARAM) || !s->depth) return 1;
    if (inside(s->decl, c->def)) return 1;
    cp_replace(c->rw, n, "(*frame_->%S)", s->name);
    for (int i = 0; i < c->nvars; i++) {
        if (c->vars[i] == s) return 1;
    }
    c->vars[c->nvars++] = s;
    cp_str ptr = cp_rwfmt(c->rw, "(*%S)", s->name);
    c->fields = cp_rwfmt(c->rw, "%S    %D;\n", c->fields, s->ty, ptr);
    c->init = cp_rwfmt(c->rw, "%S%s&%S", c->init, c->nvars > 1 ? ", " : "", s->name);
    return 1;
}

static void rewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *def = cp_arg(self, 1);
    cp_node *outer = cp_ancestor(self, CP_D_FUNC);
    if (def->kind != CP_D_FUNC || !outer) {
        cp_rwerror(rw, self, "nested: expected a function definition inside a function");
        return;
    }
    cp_node *d = def->list;
    cp_str lifted = cp_rwfmt(rw, "%S_%S", outer->list->text, d->text);

    nested c = {rw, def, 0, 0, {0}, {0}};
    c.vars = cp_rwalloc(rw, (ptrdiff_t)sizeof(cp_sym *) * (def->endtok - def->tok));
    cp_walk(def->a, capture, &c);

    // the parameters as written, after the frame
    cp_str params = {0};
    for (cp_node *p = d->type->params; p; p = p->next) {
        int isvoid = !p->next && p == d->type->params && p->list && !p->list->text.len &&
                     cp_typeis(p->list->ty, CP_IS_VOID);
        if (!isvoid) params = cp_rwfmt(rw, "%S, %N", params, p);
    }

    // calls: the lifted name, and the frame first
    for (cp_symref *r = d->sym ? d->sym->refs : 0; r; r = r->next) {
        cp_node *call = r->node->parent;
        if (!call || call->kind != CP_E_CALL || call->a != r->node) {
            cp_rwerror(rw, r->node, "nested function %S used other than in a call", d->text);
            continue;
        }
        char const *frame = inside(call, def) ? "frame_" : "&frame_%S";
        cp_str arg = cp_rwfmt(rw, frame, d->text);
        cp_replace(rw, r->node, "%S", lifted);
        if (call->list) cp_insertbefore(rw, call->list, "%S, ", arg);
        else cp_insertend(rw, call, "%S", arg);
    }

    cp_insertbefore(rw, cp_toplevel(self),
                    "struct %S_frame {\n%S};\n%L"
                    "static %T %S(struct %S_frame *frame_%S)\n%N\n\n",
                    lifted, c.fields.len ? c.fields : cp_rwfmt(rw, "    char unused_;\n"),
                    def, d->ty->base, lifted, lifted, params, def->a);
    cp_replace(rw, self, "struct %S_frame frame_%S = {%S};", lifted, d->text, c.init);
}

static cp_ext exts[] = {
    {.where = CP_X_DECL, .syntax = "nested $decl", .rewrite = rewrite},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 1);
}
