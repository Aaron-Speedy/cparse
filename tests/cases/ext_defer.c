// Input for examples/defer.c (tests/run.sh): translated, compiled and run, it
// prints tests/cases/ext_defer.expect.
#include <stdio.h>
#include <stdlib.h>

static int log_(const char *s) { printf("%s\n", s); return 0; }

int work(int fail)
{
    char *a = malloc(10);
    defer { free(a); log_("free a"); }
    char *b = malloc(10);
    defer log_("free b"), free(b);
    if (fail) {
        defer log_("inner");
        return -1;
    }
    log_("working");
    return 42;
}

void nothing(void)
{
    defer log_("end of nothing");
    log_("in nothing");
}

int main(void)
{
    printf("%d\n", work(0));
    printf("%d\n", work(1));
    nothing();
    return 0;
}
