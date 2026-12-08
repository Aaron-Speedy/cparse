/* block items that fail to parse (macros from missing headers that take
 * statements or operators) become error items; the rest of the function
 * is kept */
int f(int x)
{
    int y = 1;
    VVA_ONLY( int z = x; )
    if (x) { y += BAD(x, ==, 3); y++; } else y--;
    return y + x;
}
int g(void) { return 2; }
