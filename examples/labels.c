// Labelled break and continue for C. A translator built on cparse's
// extensions:
//
//     rows: for (int i = 0; i < h; i++) {
//         for (int j = 0; j < w; j++) {
//             if (grid[i][j] < 0) continue rows;
//             if (grid[i][j] == want) break rows;
//         }
//     }
//
// "break rows;" leaves the loop (or switch) labelled rows, and "continue
// rows;" goes on to its next iteration. Each becomes a goto to a label
// added after the loop or at the end of its body. Plain break and
// continue are left alone, and so is a label that a goto also uses.
//     cc -o labels examples/labels.c
//     ./labels file.c -o out.c         translate a file
//     make CC="./labels cc"            or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"
#include <string.h>

// The labels given a target so far, so each is added once.
typedef struct target target;
struct target {
    target  *next;
    cp_node *label;
    int      brk, cont;
};
static target *targets;

static int same(cp_str a, cp_str b)
{
    return a.len == b.len && !memcmp(a.data, b.data, a.len);
}

static void jump(cp_rewriter *rw, cp_node *self, void *ctx)
{
    int isbreak = ctx != 0;
    cp_str name = cp_arg(self, 1)->text;
    cp_node *label = 0;
    for (cp_node *n = self->parent; n && n->kind != CP_D_FUNC && !label; n = n->parent) {
        if (n->kind == CP_S_LABEL && same(n->text, name)) label = n;
    }
    cp_node *loop = label ? label->a : 0;
    int isloop = loop && (loop->kind == CP_S_FOR || loop->kind == CP_S_WHILE ||
                          loop->kind == CP_S_DO);
    if (!isloop && !(isbreak && loop && loop->kind == CP_S_SWITCH)) {
        cp_rwerror(rw, self, "no enclosing %s labelled %S", isbreak ? "loop or switch" : "loop", name);
        return;
    }

    target *t = targets;
    while (t && t->label != label) t = t->next;
    if (!t) {
        t = cp_rwalloc(rw, sizeof(*t));
        t->label = label;
        t->next = targets;
        targets = t;
        // a label no goto uses goes, or the compiler would warn
        if (label->sym && !label->sym->nrefs) cp_replacerange(rw, label->tok, label->tok + 2, "");
    }

    if (isbreak) {
        cp_replace(rw, self, "goto %S_break;", name);
        if (!t->brk++) cp_insertafter(rw, label, " %S_break:;", name);
    } else {
        cp_replace(rw, self, "goto %S_continue;", name);
        cp_node *body = loop->b;
        if (!t->cont++) {
            if (body->kind == CP_S_COMPOUND) {
                cp_insertend(rw, body, "%S_continue:; ", name);
            } else {
                cp_insertbefore(rw, body, "{ ");
                cp_insertafter(rw, body, " %S_continue:; }", name);
            }
        }
    }
}

static void done(cp_rewriter *rw, void *ctx)
{
    (void)rw;
    (void)ctx;
    targets = 0;  // the next file starts over
}

static int yes = 1;

static cp_ext exts[] = {
    {.where = CP_X_STMT, .syntax = "break $name;", .rewrite = jump, .ctx = &yes, .finish = done},
    {.where = CP_X_STMT, .syntax = "continue $name;", .rewrite = jump, .finish = done},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 2);
}
