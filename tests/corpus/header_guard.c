// EXPECT f O(n) | static inline in guarded header
#ifndef H_
#define H_
static inline int f(int n){int s=0; for(int i=0;i<n;i++) s++; return s;}
#endif
