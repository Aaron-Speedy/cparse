// Input for examples/generics.c (tests/run.sh): translated, compiled and
// run, it prints tests/cases/ext_generics.expect.
#include <stdio.h>

typedef struct { int x, y; } point;

generic(T) T max(T a, T b)
{
    return a > b ? a : b;
}

generic(T) void swap(T *a, T *b) { T t = *a; *a = *b; *b = t; }

generic(T, U) U convert(T v) { return (U)v; }

generic(T) T sum(const T *v, int n) { T s = 0; for (int i = 0; i < n; i++) s += v[i]; return s; }

int main(void)
{
    double x = 1.5, y = 2.5;
    printf("%d %g\n", max(1, 2), max(x, y));
    printf("%d\n", max<int>(5, 3));
    printf("%ld\n", convert<double, long>(3.9));
    point p = {1, 2}, q = {3, 4};
    swap(&p, &q);
    swap(&x, &y);
    printf("%d %d %g\n", p.x, q.x, x);
    int v[] = {1, 2, 3};
    double w[] = {0.5, 0.25};
    printf("%d %g\n", sum(v, 3), sum(w, 2));
    return 0;
}
