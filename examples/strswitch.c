// switch on strings, for C. A translator built on cparse's extensions:
//
//     switch (command) {
//     case "add": total += n; break;
//     case "sub": total -= n; break;
//     case "quit":
//     case "exit": return total;
//     default: printf("unknown: %s\n", command);
//     }
//
// A switch whose controlling expression is a string compares it against
// each case with strcmp and jumps to the matching label (include
// <string.h>); fallthrough, default and break work as usual. Every other
// switch is left alone: the extension takes over C's own keyword, and
// decides by the expression's type.
//     cc -o strswitch examples/strswitch.c
//     ./strswitch file.c -o out.c      translate a file
//     make CC="./strswitch cc"         or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"

static void rewrite(cp_rewriter *, cp_node *, void *);

// Another switch, ours or C's, inside this one?
static int isswitch(cp_node *n)
{
    return n->kind == CP_S_SWITCH || (n->kind == CP_S_EXT && n->ext->rewrite == rewrite);
}

typedef struct {
    cp_rewriter *rw;
    cp_node     *self;
    cp_str       dispatch;  // the comparisons
    int          ncases, hasdefault, nbreaks;
} context;

// case "x": and default: of this switch become labels
static int32_t cases(void *ctx, cp_node *n, cp_node *parent)
{
    (void)parent;
    context *c = ctx;
    if (n != c->self && isswitch(n)) return 0;
    if (n->kind == CP_S_CASE) {
        if (!n->a || n->a->kind != CP_E_STRING || n->b) {
            cp_rwerror(c->rw, n, "case of a string switch must be a string literal");
            return 1;
        }
        int k = ++c->ncases;
        c->dispatch = cp_rwfmt(c->rw, "%Sif (!strcmp(s$#, %N)) goto case$#_%d; ", c->dispatch, n->a, k);
        cp_replacerange(c->rw, n->tok, n->c ? n->c->tok : n->endtok, "case$#_%d:", k);
    } else if (n->kind == CP_S_DEFAULT) {
        c->hasdefault = 1;
        cp_replacerange(c->rw, n->tok, n->c ? n->c->tok : n->endtok, "default$#:");
    }
    return 1;
}

// break leaves this switch, unless it is inside a loop or another switch
static int32_t breaks(void *ctx, cp_node *n, cp_node *parent)
{
    (void)parent;
    context *c = ctx;
    if (n != c->self && (isswitch(n) || n->kind == CP_S_FOR || n->kind == CP_S_WHILE ||
                         n->kind == CP_S_DO)) {
        return 0;
    }
    if (n->kind == CP_S_BREAK) {
        c->nbreaks++;
        cp_replace(c->rw, n, "goto end$#;");
    }
    return 1;
}

static void rewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *e = cp_arg(self, 1);
    cp_node *body = cp_arg(self, 2);
    cp_type *elem = cp_target(e->ty);
    int isstring = (cp_typeis(e->ty, CP_IS_POINTER) || cp_typeis(e->ty, CP_IS_ARRAY)) &&
                   cp_typeis(elem, CP_IS_INTEGER) && elem->size == 1;
    if (!isstring) return;  // C's switch: no edits, so it stays as written

    context c = {rw, self, {0}, 0, 0, 0};
    cp_walk(body, cases, &c);
    cp_walk(body, breaks, &c);
    char const *label = c.hasdefault ? "default" : "end";
    if (c.nbreaks || !c.hasdefault) {
        cp_replace(rw, self, "{ const char *s$# = $1; %Sgoto %s$#; %N end$#:; }",
                   c.dispatch, label, body);
    } else {
        cp_replace(rw, self, "{ const char *s$# = $1; %Sgoto %s$#; %N }", c.dispatch, label, body);
    }
}

static cp_ext exts[] = {
    {.where = CP_X_STMT, .syntax = "switch ($expr) $stmt", .rewrite = rewrite},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 1);
}
