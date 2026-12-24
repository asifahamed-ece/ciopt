// EXPECT f O(n log n) | n searches
#include <stdlib.h>
int cmp(const void*,const void*);
int f(int*a,int*q,int n){int c=0; for(int i=0;i<n;i++) if(bsearch(&q[i],a,n,sizeof *a,cmp)) c++; return c;}
