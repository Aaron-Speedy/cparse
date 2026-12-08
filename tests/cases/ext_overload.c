// Input for examples/overload.c (tests/run.sh): translated, compiled and
// run, it prints tests/cases/ext_overload.expect.
#include <stdio.h>

typedef struct { double r; } circle;
typedef struct { double w, h; } rect;

overload double area(circle c) { return 3 * c.r * c.r; }
overload double area(rect r) { return r.w * r.h; }
overload double area(const rect *r) { return area(*r); }

overload int add(int a, int b) { return a + b; }
overload double add(double a, double b) { return a + b + 0.5; }
overload const char *add(const char *s, int n) { return s + n; }

overload void show(int v) { printf("int %d\n", v); }
overload void show(double v) { printf("double %g\n", v); }
overload void show(const char *s) { printf("string %s\n", s); }
overload void show(void) { puts("nothing"); }

int main(void)
{
    circle c = {1};
    rect r = {2, 3};
    double (*f)(circle) = area_1;
    show(area(c));
    show(area(r));
    show(area(&r));
    show(add(1, 2));
    show(add(1.0, 2.0));
    show(add("hello", 2));
    show(add(1, 2) * 2);
    show();
    show(f(c));
    char buf[] = "array";
    show(buf);
    show('x');
    return 0;
}
