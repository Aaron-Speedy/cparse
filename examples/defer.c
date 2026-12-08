// defer for C. A translator built on cparse's extensions:
//
//     FILE *f = fopen(path, "r");
//     if (!f) return -1;
//     defer fclose(f);
//     ...
//     return count;  // fclose(f) runs after count is evaluated
//
// Deferred statements run, last first, at the end of their block and
// before each return that follows them. (break, continue and goto out of
// the block are left out: they would be handled like return.)
//     cc -o defer examples/defer.c
//     ./defer file.c -o out.c          translate a file
//     make CC="./defer cc"             or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"

static void rewrite(cp_rewriter *, cp_node *, void *);

static int isdefer(cp_node *n)
{
    return n && n->kind == CP_S_EXT && n->ext->rewrite == rewrite;
}

// The deferred statements in effect at n, latest first.
static cp_str pending(cp_rewriter *rw, cp_node *n)
{
    cp_str r = {0};
    for (cp_node *child = n, *b = n->parent; b; child = b, b = b->parent) {
        if (b->kind == CP_D_FUNC) break;
        if (b->kind != CP_S_COMPOUND) continue;
        cp_str here = {0};
        for (cp_node *s = b->list; s && s != child; s = s->next) {
            if (isdefer(s)) here = cp_rwfmt(rw, "%N %S", cp_arg(s, 1), here);
        }
        r = cp_rwfmt(rw, "%S%S", r, here);
    }
    return r;
}

typedef struct {
    cp_rewriter *rw;
    cp_type     *type;  // the function's return type
} context;

static int32_t visit(void *ctx, cp_node *n, cp_node *parent)
{
    (void)parent;
    context *c = ctx;
    if (n->kind != CP_S_RETURN) return 1;
    cp_str run = pending(c->rw, n);
    if (n->a) {
        cp_replace(c->rw, n, "{ %T ret$# = %N; %Sreturn ret$#; }", c->type, n->a, run);
    } else {
        cp_replace(c->rw, n, "{ %Sreturn; }", run);
    }
    return 1;
}

static void rewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *block = self->parent;
    cp_node *func = cp_ancestor(self, CP_D_FUNC);
    if (!block || block->kind != CP_S_COMPOUND || !func) {
        cp_rwerror(rw, self, "defer must be a statement in a function's block");
        return;
    }
    cp_remove(rw, self);

    // Every return after it gets all the deferred statements in effect
    // there. Each defer rewrites them the same way, and the last one,
    // which sees all the others, wins.
    context c = {rw, func->list->ty->base};
    for (cp_node *s = self->next; s; s = s->next) cp_walk(s, visit, &c);

    // The block's end, once, by its last defer.
    cp_node *last = 0;
    for (cp_node *s = block->list; s; s = s->next) last = s;
    for (cp_node *s = self->next; s; s = s->next) {
        if (isdefer(s)) return;
    }
    if (last && last->kind != CP_S_RETURN) {
        cp_str run = {0};
        for (cp_node *s = block->list; s; s = s->next) {
            if (isdefer(s)) run = cp_rwfmt(rw, "%N %S", cp_arg(s, 1), run);
        }
        cp_insertend(rw, block, "%S", run);
    }
}

static cp_ext exts[] = {
    {.where = CP_X_STMT, .syntax = "defer $stmt", .rewrite = rewrite},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 1);
}
