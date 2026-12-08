// Input for examples/infer.c (tests/run.sh): translated, compiled and run,
// it prints tests/cases/ext_infer.expect.
#include <stdio.h>
#include <string.h>

typedef struct { int x, y; } point;

infer half(double x) { return x / 2; }
infer twice(int n) { return n * 2; }
infer pick(int c) { if (c) return 1; return 2.5; }
infer quarter(double x) { return half(half(x)); }
infer greet(void) { puts("hello"); }
infer origin(void) { point p = {0, 0}; return p; }
infer fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }

let scale = 3;

int main(void)
{
    point pts[] = {{1, 2}, {3, 4}};
    let n = strlen("four") + 1;
    let first = &pts[0];
    let all = pts;
    let h = half(n);
    let q = quarter(8);
    let o = origin();
    let msg = "text";
    greet();
    printf("%zu %d %d %g %g %d %s\n", n, first->y, all[1].x, h, q, o.x, msg);
    printf("%d %g %g %d %d\n", twice(scale), pick(1), pick(0), fact(5), (int)sizeof(n));
    return 0;
}
