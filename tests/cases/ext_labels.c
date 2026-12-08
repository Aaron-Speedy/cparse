// Input for examples/labels.c (tests/run.sh): translated, compiled and run, it
// prints tests/cases/ext_labels.expect.
#include <stdio.h>

int main(void)
{
    int grid[3][4] = {{1, -1, 2, 3}, {4, 5, 6, 7}, {8, 9, 10, 11}};
    int seen = 0;
    rows: for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            if (grid[i][j] < 0) continue rows;
            if (grid[i][j] == 9) break rows;
            seen += grid[i][j];
            if (j == 3) break;
        }
    }
    printf("%d\n", seen);

    int n = 0;
    outer: while (n < 100)
        for (;;) {
            n++;
            if (n % 10 == 0) continue outer;
            if (n > 25) break outer;
        }
    printf("%d\n", n);

    int k = 0;
    sw: switch (k) {
    case 0:
        for (int i = 0; i < 5; i++) {
            if (i == 2) break sw;
            printf("i %d\n", i);
        }
        puts("not reached");
    }
    loop: do {
        k++;
        switch (k) {
        case 3: continue loop;
        case 6: break loop;
        }
        printf("k %d\n", k);
    } while (k < 10);
    return 0;
}
