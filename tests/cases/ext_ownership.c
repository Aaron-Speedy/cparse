// Input for examples/ownership.c (tests/run.sh): correct code, which it
// must accept and which then builds and prints
// tests/cases/ext_ownership.expect.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct node { struct node *next; char *text; } node;

char *own dup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *own p = malloc(n);
    if (!p) return 0;
    memcpy(p, s, n);
    return p;
}

// takes ownership of text
static void push(node **list, char *own text)
{
    node *n = malloc(sizeof(*n));
    if (n == NULL) {
        free(text);
        return;
    }
    n->text = text;
    n->next = *list;
    *list = n;
}

static size_t total(const node *n)
{
    size_t t = 0;
    for (; n; n = n->next) t += strlen(n->text);
    return t;
}

int main(void)
{
    node *list = 0;
    const char *words[] = {"own", "the", "memory"};
    for (int i = 0; i < 3; i++) {
        char *own w = dup(words[i]);
        if (!w) continue;
        if (strlen(w) > 5) {
            free(w);
            continue;
        }
        push(&list, w);
    }
    char *own last = dup("end");
    char *own moved = last;
    printf("%zu %s\n", total(list), moved ? moved : "-");
    free(moved);
    while (list) {
        node *n = list;
        list = n->next;
        free(n->text);
        free(n);
    }
    return 0;
}
