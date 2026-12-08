// Function overloading for C. A translator built on cparse's extensions:
//
//     overload double area(circle c) { return 3.14159 * c.r * c.r; }
//     overload double area(rect r) { return r.w * r.h; }
//     overload int add(int a, int b) { return a + b; }
//     overload char *add(char *s, int n) { return s + n; }
//     ...
//     printf("%g %g\n", area(c), area(r));
//
// Each overload is renamed (area_1, area_2, ...), and each call goes to
// the one whose parameters best fit the arguments' types: the same type
// first, then the same kind of arithmetic, then any arithmetic or
// pointer conversion. The choice is made while parsing, so the call has
// the chosen function's return type. A call no overload fits, or that
// two fit equally, is an error.
//     cc -o overload examples/overload.c
//     ./overload file.c -o out.c       translate a file
//     make CC="./overload cc"          or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"
#include <string.h>

enum { MAXOVERLOADS = 32 };

// The overloads of one name.
typedef struct set set;
struct set {
    set     *next;
    cp_unit *unit;
    cp_str   name;
    cp_node *defs[MAXOVERLOADS];  // their declarators
    int      n;
    cp_ext   call;                // "name($exprs)"
};
static set *sets;

static int same(cp_str a, cp_str b)
{
    return a.len == b.len && !memcmp(a.data, b.data, a.len);
}

// How well an argument fits a parameter: 0 not at all, up to 3 exactly.
static int fit(cp_type *param, cp_type *arg)
{
    if (cp_typeis(arg, CP_IS_ARRAY) || cp_typeis(arg, CP_IS_FUNC)) {
        // decays to a pointer
        if (!cp_typeis(param, CP_IS_POINTER)) return 0;
        cp_type *to = cp_typeis(arg, CP_IS_ARRAY) ? cp_target(arg) : arg;
        return cp_sametype(cp_target(param), to) ? 3 : cp_typeis(cp_target(param), CP_IS_VOID);
    }
    if (cp_sametype(param, arg)) return 3;
    if (cp_typeis(param, CP_IS_ARITH) && cp_typeis(arg, CP_IS_ARITH)) {
        int kind = cp_typeis(param, CP_IS_INTEGER) == cp_typeis(arg, CP_IS_INTEGER);
        return 1 + kind;
    }
    if (cp_typeis(param, CP_IS_POINTER) && cp_typeis(arg, CP_IS_POINTER)) {
        if (cp_sametype(cp_target(param), cp_target(arg))) return 3;
        return cp_typeis(cp_target(param), CP_IS_VOID) || cp_typeis(cp_target(arg), CP_IS_VOID);
    }
    return 0;
}

// The overload a call goes to: n->ref, and the call's type.
static void resolve(cp_xparser *x, cp_node *self, void *ctx)
{
    set *s = ctx;
    int best = 0, nbest = 0;
    for (int i = 0; i < s->n; i++) {
        cp_type *fn = s->defs[i]->ty;
        int score = 0, nargs = 0;
        for (cp_node *a = cp_arg(self, 1); a; a = a->next, nargs++) {
            if (nargs >= fn->nargs) {
                score = cp_typeis(fn, CP_IS_VARIADIC) ? score + 1 : -1;
                if (score < 0) break;
                continue;
            }
            int f = fit(fn->args[nargs], a->ty);
            if (!f) {
                score = -1;
                break;
            }
            score += f;
        }
        if (score < 0 || nargs < fn->nargs) continue;
        score++;  // so that a call without arguments counts
        if (score > best) {
            best = score;
            nbest = 1;
            self->ref = s->defs[i];
        } else if (score == best) {
            nbest++;
        }
    }
    if (nbest != 1) {
        self->ref = 0;
        cp_xwarn(x, self, nbest ? "ambiguous overloaded call" : "no overload fits this call");
        return;
    }
    self->ty = self->ref->ty->base;
}

static int indexof(set *s, cp_node *d)
{
    for (int i = 0; i < s->n; i++) {
        if (s->defs[i] == d) return i + 1;
    }
    return 0;
}

static void callrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    set *s = ctx;
    if (!self->ref) {
        cp_rwerror(rw, self, "no single overload of %S fits this call", s->name);
        return;
    }
    cp_replace(rw, self, "%S_%d($1)", s->name, indexof(s, self->ref));
}

// After "overload T name(...)", calls of name go through resolve.
static void define(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *def = cp_arg(self, 1);
    cp_node *d = def->list;
    if ((def->kind != CP_D_FUNC && def->kind != CP_D_DECL) || !d || d->next ||
        !cp_typeis(d->ty, CP_IS_FUNC)) {
        cp_xerror(x, "overload: expected one function");
    }
    set *s = sets;
    while (s && !(s->unit == cp_xunit(x) && same(s->name, d->text))) s = s->next;
    if (!s) {
        s = cp_xalloc(x, sizeof(*s));
        s->unit = cp_xunit(x);
        s->name = d->text;
        s->call.where = CP_X_EXPR;
        s->call.syntax = cp_xfmt(x, "%S($exprs)", d->text);
        s->call.parse = resolve;
        s->call.rewrite = callrewrite;
        s->call.ctx = s;
        s->call.flags = CP_XF_OVERRIDE;
        s->next = sets;
        sets = s;
        cp_xdefine(x, &s->call);
    }
    if (s->n == MAXOVERLOADS) cp_xerror(x, "overload: too many overloads");
    s->defs[s->n++] = d;
}

// "overload" goes, and the function gets its number.
static void rewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_node *d = cp_arg(self, 1)->list;
    set *s = sets;
    while (s && !(s->unit == cp_rwunit(rw) && same(s->name, d->text))) s = s->next;
    cp_token *toks = cp_rwunit(rw)->toks;
    int32_t name = d->tok;
    while (name < d->endtok && !(toks[name].kind == CP_IDENT && same(toks[name].text, d->text))) {
        name++;
    }
    cp_replacerange(rw, self->tok, self->tok + 1, "");
    cp_replacerange(rw, name, name + 1, "%S_%d", d->text, s ? indexof(s, d) : 0);
}

static cp_ext exts[] = {
    {.where = CP_X_DECL, .syntax = "overload $decl", .parse = define, .rewrite = rewrite},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, 1);
}
