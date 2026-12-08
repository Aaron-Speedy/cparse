// extensions the fuzz target turns on (cparse.c): a seed using each
generic(T) T max(T a, T b) { return a > b ? a : b; }
names red, green, blue;
ptr(int) p;
int f(int *a, int n)
{
    int arr[4] = {0};
    unless (n) return 0;
    foreach (int x in arr) n += x;
    when (n > 1) n--; or (n < 0) n++; otherwise n = 0;
    block outer { n += (int)countof(arr) + max<int>(1, 2); }
    puts(quote(a + b));
    show(n, a, int, char *);
    return n + green;
}
int g(int n)
{
    rows: for (;;) { switch (n) { case 1: break rows; } yield n; yield; }
    int (*f)(int, char *) = lambda int (int a, char *b) { return a + *b; };
    return f(n, "x");
}
own char *dup(const char *s);
@ test int h(char *own p, char *lifetime(a) q)
{
    match (*p) { case 1: return 1; case 2: { return 2; } default: break; }
    pick (1) [2, 3] (4) return cube(2) + square(3) |> abs + 5! % 3;
    int area(int);
    return area(*q) + (area)(1);
}
