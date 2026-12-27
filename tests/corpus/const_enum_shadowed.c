// EXPECT param O(n) | the parameter hides the enumerator
// EXPECT local O(n) | so does a local
// EXPECT knr O(n) | and a K&R parameter
// EXPECT in_for O(n) | and a loop variable
// EXPECT after_block O(1) | the local's block has ended
// EXPECT before_local O(1) | the local comes later
// EXPECT inner_enum O(1) | an enumerator can hide a parameter
// EXPECT after_inner_enum O(n) | which is back after the block
// EXPECT other_block O(n) | an enumerator of another function
// EXPECT prototype_only O(1) | the name is a parameter of cb, not of this function
// EXPECT array_size O(n) | a local array of the same name is no constant
// EXPECT after_for O(1) | the loop variable ends with its loop
// PARSES
enum { count = 8 };
int total;
int param(int *a, int count) { int s = 0; for (int i = 0; i < count; i++) s += a[i]; return s; }
int local(int *a, int n) { int s = 0; int count = n; for (int i = 0; i < count; i++) s += a[i]; return s; }
int knr(a, count) int *a; int count; { int s = 0, i; for (i = 0; i < count; i++) s += a[i]; return s; }
int in_for(int *a, int n) { int s = 0; for (int count = n; count > 0; count--) s += a[count]; return s; }
int after_block(int *a, int n)
{
    int s = 0;
    { int count = n; s += count; }
    for (int i = 0; i < count; i++) s += a[i];
    return s;
}
int before_local(int *a, int n)
{
    int s = 0;
    for (int i = 0; i < count; i++) s += a[i];
    int count = n;
    return s + count;
}
int inner_enum(int *a, int n)
{
    enum { n = 4 };
    int s = 0;
    for (int i = 0; i < n; i++) s += a[i];
    return s;
}
int after_inner_enum(int *a, int n)
{
    int s = 0;
    { enum { n = 4 }; s += n; }
    for (int i = 0; i < n; i++) s += a[i];
    return s;
}
void declares(void) { enum { total = 3 }; }
int other_block(int *a) { int s = 0; for (int i = 0; i < total; i++) s += a[i]; return s; }
int prototype_only(int *a, int (*cb)(int count)) { int s = 0; for (int i = 0; i < count; i++) s += cb(a[i]); return s; }
int array_size(char *t) { char count[80]; int s = 0; strcpy(count, t); for (int i = 0; count[i]; i++) s++; return s; }
int after_for(int *a)
{
    int s = 0;
    for (int count = 3; count > 0; count--) s += count;
    for (int i = 0; i < count; i++) s += a[i];
    return s;
}
