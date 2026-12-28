// EXPECT before O(1) | the macro is defined
// EXPECT after O(n) | n is the parameter
// EXPECT again O(1) | defined a second time
// EXPECT last O(n) | and removed again
// PARSES
#define n 5
int before(int *a) { int s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
#undef n
int after(int *a, int n) { int s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
#define SIZE 8
#undef SIZE     /* small */
#define SIZE 16
int again(int *a) { int s = 0; for (int i = 0; i < SIZE; i++) s += a[i]; return s; }
#  undef SIZE
int SIZE;
int last(int *a) { int s = 0; for (int i = 0; i < SIZE; i++) s += a[i]; return s; }
