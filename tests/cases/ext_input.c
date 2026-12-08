// Extended C for tests/ext.c: translated, compiled and run, it must print
// tests/cases/ext_input.expect.
#include <stdio.h>
#include <string.h>

typedef struct { int x, y; } point;
void run_tests(void);

enum_strings(color, red, green, blue);

test "arithmetic" {
    unless (1 + 1 == 2) puts("broken");
}

test "lambda" {
    int (*twice)(int) = lambda int (int v) { return 2*v; };
    int (*add)(int, int) = lambda int (int a, int b) { return a + b; };
    show(twice(21), add(1, 2));
}

@ inline int square(int v) { return v * v; }
@ hidden int negate(int v) { return -v; }

static int sum(ptr(int) values, int n)
{
    int total = 0;
    for (int i = 0; i < n; i++) total += values[i];
    return total;
}

int main(void)
{
    int values[] = {1, 2, 3, 4};
    int total = 0;
    foreach (int v in values) {
        unless (v % 2) total += v;  // the even ones
    }
    show(total, sum(values, (int)countof(values)), 2.5, "text");

    point a = {1, 2}, b = {3, 4};
    swap(a, b);
    swap(a.x, a.y);
    show(a.x, a.y, b.x, b.y);

    ptr(const char) name = color_names[green];
    when (strcmp(name, "green") == 0) puts("green");
    when (0) puts("no"); otherwise puts("otherwise");
    when (0) puts("no");
    nothing;
    unless_more (1) puts("no"); or (0) puts("or"); or (1) puts("no");
    for (int i = 0; i < 4; i++) {
        match (i) {
        case 0: puts("zero");
        case 1 + 1: { puts("two"); }
        default: puts("other");
        }
    }
    match (total) { }

    foreach (point p in ((point[]){{5, 6}, {7, 8}})) {
        foreach (int c in ((int[]){p.x, p.y})) total += c;
    }
    show(total, countof(values) + 1);
    puts(quote(a + b * c));
    run_tests();
    show(3 |> square |> negate, 0 ?? 7, 2 + 2 |> square);
    return 0;
}
