// An ownership checker for C. Mark the pointers that own memory, and it
// follows every path through each function to find leaks, double frees
// and uses after free:
//
//     char *own dup(const char *s);      // returns memory the caller owns
//     void keep(struct list *l, char *own s);  // takes ownership of s
//
//     int count(const char *path)
//     {
//         char *own buf = malloc(4096);
//         if (!buf) return -1;           // fine: buf owns nothing here
//         int n = read_into(buf, path);  // lending it is fine
//         if (n < 0) return -1;          // error: buf leaks on this path
//         free(buf);
//         return n;
//     }
//
// A variable marked own owns memory once it is assigned the result of a
// call that returns own (or malloc, calloc, realloc, strdup), or another
// owner, which gives it up. Its ownership ends when it is passed to free
// or to an own parameter, returned, or stored somewhere else. Using it
// after that is an error, ending it twice is a double free, and owning
// memory when its lifetime ends or when it is assigned again is a leak.
// Tests against null are followed, so after "if (!p) return;" p owns
// nothing on the return path. Parameters marked own start out owning.
//
// It is built only from cparse's general parts: an annotation (own), a
// pass over every function, its control flow graph and the dataflow
// solver. Nothing in cparse knows about ownership. The annotation is
// erased from the output, so the code builds as usual:
//     cc -o ownership examples/ownership.c
//     ./ownership file.c -o out.c      check and translate a file
//     make CC="./ownership cc"         or check during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"
#include <stdint.h>
#include <string.h>

enum { MAXVARS = 64 };

typedef struct {
    uint64_t owns;  // may own memory
    uint64_t gone;  // may have been freed or given away
} state;

typedef struct {
    cp_rewriter *rw;
    cp_node     *vars[MAXVARS];  // the declarators marked own
    int          nvars;
    int          report;         // replaying for diagnostics
} checker;

static int named(cp_str s, char const *name)
{
    return s.len == (ptrdiff_t)strlen(name) && !memcmp(s.data, name, (size_t)s.len);
}

// The tracked variable a declarator declares, or -1.
static int declared(checker *c, cp_node *d)
{
    for (int i = 0; d && i < c->nvars; i++) {
        if (c->vars[i] == d || (d->sym && c->vars[i]->sym == d->sym)) return i;
    }
    return -1;
}

// The tracked variable an expression names, or -1.
static int var(checker *c, cp_node *e)
{
    while (e && e->kind == CP_E_CAST) e = e->a;
    return e && e->kind == CP_E_IDENT ? declared(c, e->ref) : -1;
}

static int isnull(cp_node *e)
{
    return e && e->isconst == 1 && e->cval == 0;
}

// Does a call return memory its caller owns?
static int owncall(cp_node *e)
{
    cp_sym *f = cp_callee(e);
    if (!f) return 0;
    if (named(f->name, "malloc") || named(f->name, "calloc") || named(f->name, "realloc") ||
        named(f->name, "strdup") || named(f->name, "strndup")) {
        return 1;
    }
    return f->decl && cp_annotation(f->decl, "own") != 0;
}

// Does argument i of a call take ownership?
static int ownparam(cp_node *call, int i)
{
    cp_sym *f = cp_callee(call);
    if (!f) return 0;
    if (named(f->name, "free") || (named(f->name, "realloc") && i == 0)) return 1;
    cp_node *d = f->decl;
    cp_node *p = d && d->type && d->type->kind == CP_T_FUNC ? d->type->params : 0;
    for (; p && i > 0; p = p->next) i--;
    return p && p->list && cp_annotation(p->list, "own") != 0;
}

static void use(checker *c, state *s, int v, cp_node *at)
{
    if (c->report && (s->gone >> v & 1)) {
        cp_rwerror(c->rw, at, "%S may be used after it was freed or given away", c->vars[v]->text);
    }
}

// Ownership of v ends here: freed, passed on, returned, stored.
static void release(checker *c, state *s, int v, cp_node *at, int freeing)
{
    if (c->report && (s->gone >> v & 1)) {
        cp_rwerror(c->rw, at, freeing ? "%S may be freed twice" : "%S may be used after it was freed",
                   c->vars[v]->text);
    }
    s->owns &= ~((uint64_t)1 << v);
    s->gone |= (uint64_t)1 << v;
}

static void expr(checker *c, state *s, cp_node *e);

// v takes what e gives: memory from an owning call or another owner.
static void assign(checker *c, state *s, int v, cp_node *e, cp_node *at)
{
    int from = var(c, e);
    int owns = 0;
    if (from >= 0) {
        use(c, s, from, e);
        owns = s->owns >> from & 1;
        release(c, s, from, e, 0);
    } else {
        expr(c, s, e);
        owns = owncall(e);
    }
    if (c->report && (s->owns >> v & 1)) {
        cp_rwerror(c->rw, at, "%S is assigned while it may own memory, which leaks", c->vars[v]->text);
    }
    uint64_t bit = (uint64_t)1 << v;
    s->owns = owns ? s->owns | bit : s->owns & ~bit;
    s->gone &= ~bit;
}

static void expr(checker *c, state *s, cp_node *e)
{
    if (!e) return;
    int v = var(c, e);
    if (v >= 0) {
        use(c, s, v, e);
        return;
    }
    switch (e->kind) {
    case CP_E_ASSIGN: {
        int to = e->op == CP_ASSIGN ? var(c, e->a) : -1;
        if (to >= 0) {
            assign(c, s, to, e->b, e);
        } else if (e->op == CP_ASSIGN && var(c, e->b) >= 0) {
            expr(c, s, e->a);
            int from = var(c, e->b);  // stored elsewhere: given away
            use(c, s, from, e->b);
            release(c, s, from, e->b, 0);
        } else {
            expr(c, s, e->b);
            expr(c, s, e->a);
        }
    } break;
    case CP_E_CALL: {
        expr(c, s, e->a);
        int i = 0;
        for (cp_node *arg = e->list; arg; arg = arg->next, i++) {
            int a = var(c, arg);
            if (a >= 0 && ownparam(e, i)) {
                release(c, s, a, arg, cp_callee(e) && named(cp_callee(e)->name, "free"));
            } else {
                expr(c, s, arg);
            }
        }
    } break;
    case CP_E_SIZEOF: case CP_E_ALIGNOF:
        break;  // not evaluated
    default:
        expr(c, s, e->a);
        expr(c, s, e->b);
        expr(c, s, e->c);
        for (cp_node *k = e->list; k; k = k->next) expr(c, s, k);
    }
}

static void step(checker *c, state *s, cp_step *st)
{
    cp_node *n = st->node;
    int v = n->kind == CP_D_DECLARATOR ? declared(c, n) : -1;
    uint64_t bit = v >= 0 ? (uint64_t)1 << v : 0;
    switch (st->kind) {
    case CP_STEP_DECL:
        if (v >= 0 && n->sym && n->sym->kind == CP_SYM_PARAM) {
            s->owns |= bit;  // owns on entry
            s->gone &= ~bit;
        } else if (v >= 0) {
            s->owns &= ~bit;
            s->gone &= ~bit;
            if (n->a) assign(c, s, v, n->a, n);
        } else if (n->a) {
            int from = var(c, n->a);
            if (from >= 0) use(c, s, from, n->a); else expr(c, s, n->a);
        }
        break;
    case CP_STEP_EVAL:
        if (st->at->kind == CP_S_RETURN && var(c, n) >= 0) {
            use(c, s, var(c, n), n);
            release(c, s, var(c, n), n, 0);  // returned: the caller owns it
        } else {
            expr(c, s, n);
        }
        break;
    case CP_STEP_KILL:
        if (v >= 0 && c->report && (s->owns & bit)) {
            cp_rwerror(c->rw, st->at, "%S may still own memory here, which leaks", n->text);
        }
        s->owns &= ~bit;
        s->gone &= ~bit;
        break;
    }
}

static void init(void *ctx, cp_block *b, void *st)
{
    (void)ctx;
    (void)b;
    memset(st, 0, sizeof(state));
}

static void merge(void *ctx, void *into, void const *from)
{
    (void)ctx;
    state *a = into;
    state const *b = from;
    a->owns |= b->owns;
    a->gone |= b->gone;
}

static void transfer(void *ctx, cp_block *b, void *st)
{
    for (int i = 0; i < b->nsteps; i++) step(ctx, st, &b->steps[i]);
}

// After "if (p)", "if (!p)", "if (p == NULL)" or "if (p != 0)", p owns
// nothing where it is null.
static void edge(void *ctx, cp_block *from, int32_t succ, void *st)
{
    checker *c = ctx;
    cp_node *e = from->cond;
    int truth = succ == 0;
    if (!e || from->nsucc != 2) return;
    while (e->kind == CP_E_UNARY && e->op == CP_NOT) {
        e = e->a;
        truth = !truth;
    }
    int v = var(c, e), nullwhen = 0;
    if (v >= 0) {
        nullwhen = 0;  // "p": null when false
    } else if (e->kind == CP_E_BINARY && (e->op == CP_EQ || e->op == CP_NE)) {
        cp_node *other = isnull(e->b) ? e->a : isnull(e->a) ? e->b : 0;
        v = var(c, other);
        nullwhen = e->op == CP_EQ;
    }
    if (v >= 0 && truth == nullwhen) {
        state *s = st;
        s->owns &= ~((uint64_t)1 << v);
        s->gone &= ~((uint64_t)1 << v);
    }
}

static int32_t collect(void *ctx, cp_node *n, cp_node *parent)
{
    (void)parent;
    checker *c = ctx;
    if (n->kind == CP_D_DECLARATOR && n->text.len && cp_annotation(n, "own")) {
        if (c->nvars == MAXVARS) {
            cp_rwerror(c->rw, n, "too many owning variables in one function");
            return -1;
        }
        c->vars[c->nvars++] = n;
    }
    return 1;
}

// A pass over every node: check each function definition.
static void check(cp_rewriter *rw, cp_node *n, void *ctx)
{
    (void)ctx;
    if (n->kind != CP_D_FUNC || !n->a) return;
    checker c = {0};
    c.rw = rw;
    cp_walkall(n->list, collect, &c);  // the parameters
    cp_walkall(n->a, collect, &c);
    if (!c.nvars) return;
    cp_cfg *g = cp_buildcfg(cp_rwarena(rw), n);
    state *in = g ? cp_dataflow(cp_rwarena(rw), g, 0, sizeof(state), &c, init, merge, transfer, edge) : 0;
    if (!in) {
        cp_rwerror(rw, n, "out of memory");
        return;
    }
    c.report = 1;
    for (int i = 0; i < g->nblocks; i++) {
        state s = in[i];
        cp_block *b = g->blocks[i];
        if (!b->npred && b != g->entry) continue;  // unreachable
        for (int k = 0; k < b->nsteps; k++) step(&c, &s, &b->steps[k]);
    }
}

static cp_ext exts[] = {
    {.where = CP_X_ANNOT, .syntax = "own"},
    {.where = CP_X_NODE, .rewrite = check},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 2);
}
