// Input for examples/extend.c (tests/run.sh): translated, compiled and run, it
// prints tests/cases/ext_extend.expect.
#include <stdio.h>
typedef struct { int x, y; } vec2;
#define N 3
int main(void)
{
    int values[N] = {1, 2, 3}, total = 0;
    vec2 a = {1, 2}, b = {3, 4};
    foreach (int x in values) total += x;
    unless (total == 6) puts("bad");
    repeat (2) unless (0) puts("hi");
    swap(a, b);
    swap(a.x, a.y);
    printf("%d %d %d %d %d\n", total, a.x, a.y, b.x, b.y);
    return 0;
}
