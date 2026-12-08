// Input for examples/strswitch.c (tests/run.sh): translated, compiled and
// run, it prints tests/cases/ext_strswitch.expect.
#include <stdio.h>
#include <string.h>

static int run(const char *command, int total, int n)
{
    switch (command) {
    case "add": total += n; break;
    case "sub": total -= n; break;
    case "twice":
        for (int i = 0; i < 2; i++) {
            if (i == 1) break;      // the loop's
            total += n;
        }
        total += n;
        break;
    case "quit":
    case "exit": return -1;
    default:
        switch (n) {                // C's own
        case 1: total = 100; break;
        default: total = 0;
        }
    }
    return total;
}

int main(void)
{
    const char *cmds[] = {"add", "add", "sub", "twice", "nop", "exit"};
    int total = 0;
    for (int i = 0; i < 6; i++) {
        total = run(cmds[i], total, i);
        printf("%s %d\n", cmds[i], total);
    }
    char word[] = "b";
    switch (word) { case "a": puts("a"); case "b": puts("b"); case "c": puts("c"); }
    return 0;
}
