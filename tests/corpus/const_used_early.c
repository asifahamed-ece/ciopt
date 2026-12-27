// EXPECT macro O(1) | a header may define LIMIT; the default shows it is fixed
// EXPECT enumerator O(1) | a constant is a constant in the whole file
// EXPECT hidden O(n) | a parameter still hides it
// EXPECT before_undef O(1) | set by a header, too
// EXPECT after_undef O(n) | neither the old nor the new one
// PARSES
int macro(int *a) { int s = 0; for (int i = 0; i < LIMIT; i++) s += a[i]; return s; }
int enumerator(int *a) { int s = 0; for (int i = 0; i < len; i++) s += a[i]; return s; }
int hidden(int *a, int len) { int s = 0; for (int i = 0; i < len; i++) s += a[i]; return s; }
int before_undef(int *a) { int s = 0; for (int i = 0; i < SIZE; i++) s += a[i]; return s; }
#undef SIZE
int after_undef(int *a) { int s = 0; for (int i = 0; i < SIZE; i++) s += a[i]; return s; }
#define SIZE 9
#ifndef LIMIT
#define LIMIT 4
#endif
enum { len = 4 };
