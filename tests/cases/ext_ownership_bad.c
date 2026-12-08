// Input for examples/ownership.c (tests/run.sh): each function has a
// mistake, which must be reported as in ext_ownership_bad.expect.
#include <stdlib.h>
#include <string.h>

void consume(char *own p);

int leak_on_error(int fail)
{
    char *own buf = malloc(16);
    if (!buf) return -1;
    if (fail) return -1;
    free(buf);
    return 0;
}

void double_free(void)
{
    char *own p = malloc(8);
    free(p);
    free(p);
}

int use_after_free(void)
{
    char *own p = malloc(8);
    if (!p) return 0;
    free(p);
    return p[0];
}

void use_after_move(void)
{
    char *own p = malloc(8);
    consume(p);
    strcpy(p, "x");
}

void overwrite(void)
{
    char *own p = malloc(8);
    p = malloc(16);
    free(p);
}

void maybe(int c)
{
    char *own p = malloc(8);
    if (c) free(p);
}

void param(char *own s)
{
    (void)strlen(s);
}
