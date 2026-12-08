// Input for examples/nested.c (tests/run.sh): translated, compiled and run, it
// prints tests/cases/ext_nested.expect.
#include <stdio.h>

typedef struct { int x, y; } point;

int count_matches(int *v, int n, int want)
{
    int count = 0;
    nested void check(int x) { if (x == want) count++; }
    for (int i = 0; i < n; i++) check(v[i]);
    return count;
}

long factorial_sum(int n)
{
    long total = 0;
    int calls = 0;
    nested long fact(int k)
    {
        calls++;
        return k <= 1 ? 1 : k * fact(k - 1);
    }
    for (int i = 1; i <= n; i++) total += fact(i);
    printf("calls %d\n", calls);
    return total;
}

void points(void)
{
    point p = {1, 2};
    int grid[2][3] = {{1, 2, 3}, {4, 5, 6}};
    nested void move(int dx) { p.x += dx; grid[1][2] += dx; }
    nested void show(void) { printf("%d %d %d\n", p.x, p.y, grid[1][2]); }
    move(10);
    show();
}

int main(void)
{
    int v[] = {1, 2, 3, 2, 2};
    printf("%d\n", count_matches(v, 5, 2));
    printf("%ld\n", factorial_sum(4));
    points();
    return 0;
}
