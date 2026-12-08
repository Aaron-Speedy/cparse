// Language extensions: translate tests/cases/ext_input.c (printed to
// stdout, for the caller to compile and run), check that extended source
// prints to a fixed point, and that misuse gives errors, not bad output.
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"
#include <stdio.h>
#include <string.h>

// countof(a): an expression whose type the parse hook gives
static void counttype(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)ctx;
    self->ty = cp_xtype(x, "unsigned long");
}

// ptr(T): a type, T *
static void ptrtype(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)ctx;
    self->ty = cp_xpointer(x, cp_arg(self, 1)->ty);
}

// when (c) s [otherwise s]: an optional group
static void whenrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    if (cp_arg(self, 3)) cp_replace(rw, self, "if ($1) $2 else $3");
    else cp_replace(rw, self, "if ($1) $2");
}

// unless_more (c) s [or (c) s]...: optional syntax matched in the parse
// hook instead
static void orparse(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)ctx;
    while (cp_xaccept(x, "or")) cp_xmatch(x, self, "($expr) $stmt");
}

static void orrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_str out = cp_rwfmt(rw, "if (!($1)) $2");
    for (int i = 3; i < cp_nargs(self); i += 2) {
        out = cp_rwfmt(rw, "%S else if (!(%N)) %N", out, cp_arg(self, i), cp_arg(self, i+1));
    }
    cp_replace(rw, self, "%S", out);
}

// match (v) { case e: s ... default: s }: repeated groups, whose captures
// are lists
static void matchrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_str out = cp_rwfmt(rw, "{ long long m$# = $1; ");
    cp_node *s = cp_arg(self, 3);
    for (cp_node *e = cp_arg(self, 2); e && s; e = e->next, s = s->next) {
        out = cp_rwfmt(rw, "%Sif (m$# == (%N)) %N else ", out, e, s);
    }
    if (cp_arg(self, 4)) out = cp_rwfmt(rw, "%S$4", out);
    else out = cp_rwfmt(rw, "%S;", out);
    cp_replace(rw, self, "%S }", out);
}

// show(a, b, ...): print each value by its type
static void showrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_str out = cp_rwfmt(rw, "%s", "");
    for (cp_node *e = cp_arg(self, 1); e; e = e->next) {
        char const *f = cp_typeis(e->ty, CP_IS_FLOATING) ? "printf(\"%%g \", (double)(%N));" :
                        cp_typeis(e->ty, CP_IS_INTEGER) ? "printf(\"%%lld \", (long long)(%N));" :
                        "printf(\"%%s \", (%N));";
        out = cp_rwfmt(rw, "%S%S", out, cp_rwfmt(rw, f, e));
    }
    cp_replace(rw, self, "{ %Sputs(\"\"); }", out);
}

// enum_strings(name, a, b, c): an enum and a table of its names, which
// the parse hook declares for the code after it
static void enumparse(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)ctx;
    for (cp_node *n = cp_arg(self, 2); n; n = n->next) {
        cp_xdeclare(x, n->text, cp_xtype(x, "int"), CP_SYM_ENUMCONST);
    }
    char *table = cp_xfmt(x, "%S_names", cp_arg(self, 1)->text);
    cp_str name = {table, (ptrdiff_t)strlen(table)};
    cp_xdeclare(x, name, cp_xpointer(x, cp_xtype(x, "char")), CP_SYM_VAR);
}

static void enumrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_str names = {0}, consts = {0};
    for (cp_node *n = cp_arg(self, 2); n; n = n->next) {
        consts = cp_rwfmt(rw, "%S%S, ", consts, n->text);
        names = cp_rwfmt(rw, "%S\"%S\", ", names, n->text);
    }
    cp_replace(rw, self, "enum $1 { %S};\nstatic char const *const $1_names[] = { %S};", consts, names);
}

// lambda int (int x) { ... }: lifted to a static function before the
// declaration that uses it
static void lambdarewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    (void)ctx;
    cp_str name = cp_rwfmt(rw, "lambda_$#");
    cp_insertbefore(rw, cp_toplevel(self), "static $1 %S($2) $3\n", name);
    cp_replace(rw, self, "%S", name);
}

// test "name" { ... }: each becomes a function, and after the last one a
// run_tests() that runs them all
typedef struct {
    cp_str funcs, names;
} tests;

static void testrewrite(cp_rewriter *rw, cp_node *self, void *ctx)
{
    tests *t = ctx;
    cp_replace(rw, self, "static void test_$#(void) $2");
    t->funcs = cp_rwfmt(rw, "%Stest_$#, ", t->funcs);
    t->names = cp_rwfmt(rw, "%S%S, ", t->names, cp_rwtext(rw, cp_arg(self, 1)));
}

static void testfinish(cp_rewriter *rw, void *ctx)
{
    tests *t = ctx;
    cp_rwappend(rw, "\nvoid run_tests(void)\n{\n"
                    "    static void (*const funcs[])(void) = {%S};\n"
                    "    static char const *const names[] = {%S};\n"
                    "    for (unsigned i = 0; i < sizeof(funcs)/sizeof(*funcs); i++) {\n"
                    "        printf(\"test %%s\\n\", names[i]);\n"
                    "        funcs[i]();\n"
                    "    }\n}\n", t->funcs, t->names);
    t->funcs = t->names = (cp_str){0};
}

static tests testlist;

// x |> f has f's return type; a ?? b has a's
static void pipetype(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)x;
    (void)ctx;
    cp_type *f = cp_arg(self, 2)->ty;
    self->ty = cp_typeis(f, CP_IS_FUNC) ? cp_target(f) : cp_typeis(f, CP_IS_POINTER) ? cp_target(cp_target(f)) : 0;
}

static void ortype(cp_xparser *x, cp_node *self, void *ctx)
{
    (void)x;
    (void)ctx;
    self->ty = cp_arg(self, 1)->ty;
}

static cp_ext exts[] = {
    {.where = CP_X_STMT, .syntax = "unless ($expr) $stmt", .output = "if (!($1)) $2"},
    {.where = CP_X_STMT, .syntax = "foreach ($var in $expr) $stmt",
     .output = "for (unsigned long i$# = 0; i$# < sizeof($2)/sizeof(*$2); i$#++) {\n"
               "    $1 = $2[i$#];\n    $3\n}"},
    {.where = CP_X_STMT, .syntax = "swap($expr, $expr);", .output = "{ $t1 t$# = $1; $1 = $2; $2 = t$#; }"},
    {.where = CP_X_EXPR, .syntax = "countof($expr)", .output = "(sizeof($1)/sizeof(*$1))",
     .parse = counttype},
    {.where = CP_X_TYPE, .syntax = "ptr($type)", .output = "$1 *", .parse = ptrtype},
    {.where = CP_X_STMT, .syntax = "when ($expr) $stmt $[ otherwise $stmt $]?",
     .rewrite = whenrewrite},
    {.where = CP_X_STMT, .syntax = "unless_more ($expr) $stmt", .parse = orparse,
     .rewrite = orrewrite},
    {.where = CP_X_STMT,
     .syntax = "match ($expr) { $[ case $expr : $stmt $]* $[ default : $stmt $]? }",
     .rewrite = matchrewrite},
    {.where = CP_X_STMT, .syntax = "show($exprs);", .rewrite = showrewrite},
    {.where = CP_X_DECL, .syntax = "enum_strings($name, $names);", .parse = enumparse,
     .rewrite = enumrewrite},
    {.where = CP_X_EXPR, .syntax = "quote($tokens)", .output = "\"$1\""},
    {.where = CP_X_DECL, .syntax = "test $expr $block", .rewrite = testrewrite,
     .ctx = &testlist, .finish = testfinish},
    {.where = CP_X_EXPR, .syntax = "lambda $type ($params) $block", .rewrite = lambdarewrite},
    {.where = CP_X_STMT, .syntax = "nothing;"},
    {.where = CP_X_EXPR, .syntax = "$expr |> $expr", .output = "$2($1)", .parse = pipetype},
    {.where = CP_X_EXPR, .syntax = "$expr ?? $expr", .output = "($1 ? $1 : $2)", .parse = ortype},
    {.where = CP_X_DECL, .syntax = "@ inline $decl", .output = "static inline $1"},
    {.where = CP_X_DECL, .syntax = "@ hidden $decl", .output = "static $1"},
};
#define NEXTS (int32_t)(sizeof(exts)/sizeof(*exts))

static int fails;
#define CHECK(c, ...) do if (!(c)) { fprintf(stderr, "ext.c:%d: ", __LINE__); \
    fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); fails++; } while (0)

static cp_unit *parse(cp_arena *a, char *path, cp_str src, cp_ext *x, int32_t nx)
{
    char *args[] = {"--cc", "cc"};
    cp_config *cfg = cp_hostconfig(a, 2, args);
    cfg->exts = x;
    cfg->nexts = nx;
    return cp_parse(a, src, cp_cstr(path), cfg);
}

static int count(cp_unit *u, char const *msg)
{
    int n = 0;
    for (cp_error *e = u->errors; e; e = e->next) {
        n += !e->warning && strstr(e->msg.data ? e->msg.data : "", msg) != 0;
    }
    return n;
}

static void errors(cp_arena a, char *what, char const *code, char const *msg, int want)
{
    cp_str src = cp_cstr((char *)code);
    cp_unit *u = parse(&a, "err.c", src, exts, NEXTS);
    if (!u->nerrors) cp_transpile(&a, u);
    int n = count(u, msg);
    CHECK(n == want, "%s: %d errors \"%s\", wanted %d", what, n, msg, want);
}

int main(void)
{
    cp_arena a = cp_newarena((ptrdiff_t)1 << 30);
    char *path = "tests/cases/ext_input.c";
    cp_str src = cp_readfile(0, cp_cstr(path), &a);
    if (!src.data) { fprintf(stderr, "cannot read %s\n", path); return 1; }

    cp_arena scratch = a;
    cp_unit *u = parse(&scratch, path, src, exts, NEXTS);
    for (cp_error *e = u->errors; e; e = e->next) {
        fprintf(stderr, "%s\n", cp_errorstr(&scratch, e).data);
    }
    CHECK(u->nerrors == 0 && u->nwarnings == 0, "diagnostics for %s", path);

    // semantic information inside extensions
    cp_sym *main_ = cp_findsym(u, CP_STR("main"));
    int found = 0;
    for (cp_symref *r = main_ ? main_->callers : 0; r; r = r->next) found++;
    cp_sym *total = 0;
    for (cp_sym *s = u->syms; s; s = s->next) {
        if (s->name.len == 5 && !memcmp(s->name.data, "total", 5)) total = s;
    }
    CHECK(total && (total->flags & CP_YF_WRITTEN) && (total->flags & CP_YF_READ),
          "uses inside extensions are recorded");
    (void)found;

    // extended source prints to a fixed point
    cp_str p1 = cp_print(&scratch, u);
    cp_unit *u2 = parse(&scratch, "p1.c", p1, exts, NEXTS);
    cp_str p2 = cp_print(&scratch, u2);
    CHECK(u2->nerrors == 0, "printed source reparses");
    CHECK(p1.len == p2.len && !memcmp(p1.data, p2.data, p1.len), "print is a fixed point");

    // the translation; its tree is complete too
    CHECK(cp_dump(&scratch, u).data != 0, "dump");
    cp_str out = cp_transpile(&scratch, u);
    CHECK(out.data && u->nerrors == 0, "translation");
    for (cp_error *e = u->errors; e; e = e->next) {
        fprintf(stderr, "%s\n", cp_errorstr(&scratch, e).data);
    }
    if (out.data) fwrite(out.data, 1, (size_t)out.len, stdout);

    // without the extensions, extended source does not parse
    scratch = a;
    u = parse(&scratch, path, src, 0, 0);
    CHECK(u->nerrors > 0, "plain C rejects the extensions");

    // misuse
    errors(a, "missing word", "void f(int x) { unless x) return; }", "expected '('", 1);
    errors(a, "bad pattern", "", "unknown pattern word", 0);
    {
        cp_ext bad[] = {
            {.where = CP_X_STMT, .syntax = "oops $what"},
            {.where = CP_X_STMT, .syntax = "$expr first"},
            {.syntax = "nowhere"},
        };
        cp_arena s2 = a;
        cp_unit *b = parse(&s2, "bad.c", CP_STR("int x;"), bad, 3);
        CHECK(count(b, "unknown pattern word $what") == 1, "unknown word reported");
        CHECK(count(b, "an operator is an expression") == 1, "operator reported");
        CHECK(count(b, "bad 'where'") == 1, "where reported");
    }
    errors(a, "starts inside a macro", "#define X int y; unless\nvoid f(int x) { X (x) return; }",
           "inside a macro", 1);
    {
        // captures that came out of macros are copied expanded
        cp_arena s2 = a;
        cp_unit *b = parse(&s2, "m.c", CP_STR(
            "#define U(c, s) unless (c) s\n"
            "#define ALWAYS unless (0)\n"
            "#define ZERO 0\n"
            "int f(int x) { U(x, return 1); ALWAYS return 2; unless (ZERO) return 3; }"), exts, NEXTS);
        cp_str t = cp_transpile(&s2, b);
        CHECK(b->nerrors == 0 && t.data, "extensions in macros");
        CHECK(t.data && strstr(t.data, "{ if (!(x)) return 1; if (!(0)) return 2; if (!(ZERO)) return 3; }"),
              "extensions in macros: %s", t.data ? t.data : "");
    }
    errors(a, "missing capture", "", "capture", 0);
    {
        cp_ext two[] = {{.where = CP_X_STMT, .syntax = "twice $stmt", .output = "$1 $2"}};
        cp_arena s2 = a;
        cp_unit *b = parse(&s2, "two.c", CP_STR("void f(void) { twice return; }"), two, 1);
        cp_transpile(&s2, b);
        CHECK(count(b, "capture the extension does not have") == 1, "bad template reported");
    }
    {
        // a declared name is not a keyword
        cp_arena s2 = a;
        cp_unit *b = parse(&s2, "shadow.c",
            CP_STR("void f(void) { int unless = 1; unless++; (unless) ? 1 : 0; }"), exts, NEXTS);
        CHECK(b->nerrors == 0, "a variable named like a keyword");
        cp_str t = cp_transpile(&s2, b);
        CHECK(t.data && strstr(t.data, "unless++"), "the variable stays");
    }

    if (fails) fprintf(stderr, "ext.c: %d failures\n", fails);
    return fails != 0;
}
