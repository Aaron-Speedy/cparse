// Input for examples/coroutine.c (tests/run.sh): translated, compiled and
// run, it prints tests/cases/ext_coroutine.expect.
#include <stdio.h>
#include <string.h>

typedef struct { int x, y; } point;

coroutine int range(int from, int to, int step)
{
    for (int i = from; i < to; i += step) yield i;
}

// words of a string, one at a time
coroutine const char *words(const char *s)
{
    static char buf[64];
    while (*s) {
        while (*s == ' ') s++;
        if (!*s) return;
        int n = 0;
        while (s[n] && s[n] != ' ') n++;
        memcpy(buf, s, (size_t)n);
        buf[n] = 0;
        s += n;
        yield buf;
    }
}

coroutine point walk(int steps)
{
    point p = {0, 0};
    for (int i = 0; i < steps; i++) {
        p.x += i;
        { int i = 2; p.y += i; }
        yield p;
    }
}

coroutine void blink(int times)
{
    while (times-- > 0) {
        puts("on");
        yield;
        puts("off");
        yield;
    }
}

int main(void)
{
    struct range r = {.from = 0, .to = 10, .step = 3};
    int v;
    while (range(&r, &v)) printf("%d ", v);
    puts("");

    struct words w = {.s = "  the quick  brown fox "};
    const char *word;
    while (words(&w, &word)) printf("[%s]", word);
    puts("");

    struct walk k = {.steps = 3};
    point p;
    while (walk(&k, &p)) printf("(%d %d)", p.x, p.y);
    puts("");

    struct blink b = {.times = 2};
    while (blink(&b)) puts("-");
    return 0;
}
