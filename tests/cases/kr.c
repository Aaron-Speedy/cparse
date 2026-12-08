/* Pre-standard C: K&R definitions, implicit int, unprototyped calls. */
static count;
register_like(a, b)
    int a;
    char *b;
{
    return a + *b;
}
max(a, b) { return a > b ? a : b; }
double scale(x, f) double x; float f; { return x * f; }
int (*fp)();
int use(void) { char c = 'x'; fp = max; return register_like(1, &c) + max(2, 3) + (int)scale(2.0, 1.5f) + count; }

/* K&R parameters are adjusted like prototype ones */
int kr_decay(n, a, f) int n; int a[31][7]; int f(void);
{ return (int)sizeof(a) + n + f(); }

/* before C23 its keywords are ordinary names (git has a struct thread_local) */
struct thread_local { int alignas, static_assert; };
int constexpr = 2;
int typeof_unqual(struct thread_local *t) { return t->alignas + t->static_assert + constexpr; }
