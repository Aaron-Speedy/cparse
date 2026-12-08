// New statements for C, each defined by a pattern and a template:
//
//     unless (done) step();
//     foreach (int x in values) total += x;
//     repeat (3) puts("hi");
//     swap(a, b);
//
//     cc -o extend examples/extend.c
//     ./extend file.c -o out.c         translate a file
//     make CC="./extend cc"            or translate during a build
#define CPARSE_IMPLEMENTATION
#define CPARSE_HOSTED
#include "../cparse.h"

static cp_ext exts[] = {
    {.where = CP_X_STMT, .syntax = "unless ($expr) $stmt", .output = "if (!($1)) $2"},
    {.where = CP_X_STMT, .syntax = "foreach ($var in $expr) $stmt",
     .output = "for (size_t i$# = 0; i$# < sizeof($2)/sizeof(*$2); i$#++) { $1 = $2[i$#]; $3 }"},
    {.where = CP_X_STMT, .syntax = "repeat ($expr) $stmt",
     .output = "for (long long n$# = $1; n$# > 0; n$#--) $2"},
    {.where = CP_X_STMT, .syntax = "swap($expr, $expr);",
     .output = "{ $t1 t$# = $1; $1 = $2; $2 = t$#; }"},
};

int main(int argc, char **argv)
{
    return cp_transpilemain(argc, argv, exts, sizeof(exts)/sizeof(*exts));
}
