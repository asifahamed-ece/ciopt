// EXPECT in_branch O(n) | removed in this branch
// EXPECT in_elif O(1) | removed only in the branch before
// EXPECT after_branch O(1) | the other branches keep it
// EXPECT in_else O(n) | removed in the #else
// EXPECT after_else O(1) | defined in the first branch
// EXPECT redefined O(1) | removed only to define it again
// PARSES
#define N 8
#ifdef TINY
#undef N
int in_branch(int *a) { int s = 0; for (int i = 0; i < N; i++) s += a[i]; return s; }
#elif defined(OTHER)
int in_elif(int *a) { int s = 0; for (int i = 0; i < N; i++) s += a[i]; return s; }
#endif
int after_branch(int *a) { int s = 0; for (int i = 0; i < N; i++) s += a[i]; return s; }
#if P
#define Q 3
#else
#undef Q
int in_else(int *a) { int s = 0; for (int i = 0; i < Q; i++) s += a[i]; return s; }
#endif
int after_else(int *a) { int s = 0; for (int i = 0; i < Q; i++) s += a[i]; return s; }
#ifdef R
#undef R
#endif
#define R 16
int redefined(int *a) { int s = 0; for (int i = 0; i < R; i++) s += a[i]; return s; }
