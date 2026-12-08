/* semantic mistakes cparse warns about (tests/run.sh compares the
   warnings with warnings.expect) */
struct s { int a; };
int member(void) { struct s x = {0}; return (int)sizeof x.nope; }
typedef char negative[sizeof(char) == sizeof(int) ? -1 : -1];
int twice(void);
int twice(int);
int cast_inc(int x) { return ++(int)x; }
struct opaque;
int incomplete(struct opaque *o) { return o->field; }
int two(int a, int b);
int wrongcount(void) { return two(1) + two(1, 2, 3); }
