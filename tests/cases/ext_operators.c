// Input for examples/operators.c (tests/run.sh): translated, compiled and
// run, it prints tests/cases/ext_operators.expect.
#include <stdio.h>
#include <math.h>

typedef struct { double x, y; } vec;

static vec vec_add(vec a, vec b) { return (vec){a.x + b.x, a.y + b.y}; }
static vec vec_sub(vec a, vec b) { return (vec){a.x - b.x, a.y - b.y}; }
static vec vec_mul(vec a, double k) { return (vec){a.x * k, a.y * k}; }
static vec vec_neg(vec a) { return (vec){-a.x, -a.y}; }
static int vec_eq(vec a, vec b) { return a.x == b.x && a.y == b.y; }
static double vec_dot(vec a, vec b) { return a.x * b.x + a.y * b.y; }
static double vec_len(vec a) { return sqrt(a.dot(a)); }
static void vec_scale(vec *v, double k) { v->x *= k; v->y *= k; }
static void vec_print(vec v) { printf("(%g, %g)\n", v.x, v.y); }

struct money { long cents; };
static struct money money_add(struct money a, struct money b) { return (struct money){a.cents + b.cents}; }

int main(void)
{
    vec a = {1, 2}, b = {3, 4};
    vec c = a + b * 2;
    c.print();
    (c - a).print();
    (-a).print();
    printf("%g %g %d %d\n", a.dot(b), b.len() * 2, a == a, a + b == b + a);
    vec *p = &c;
    p->scale(0.5);
    p->print();
    c += a;
    c.print();
    struct money m = {150}, n = {275};
    m += n;
    printf("%ld\n", (m + n).cents);
    int i = 1 + 2 * 3;  // numbers are left alone
    printf("%d\n", i);
    return 0;
}
