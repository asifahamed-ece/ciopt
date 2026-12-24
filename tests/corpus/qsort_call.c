// EXPECT f O(n log n) | README contract; ISO C itself gives no bound
#include <stdlib.h>
int cmp(const void*,const void*);
void f(int*a,int n){ qsort(a,n,sizeof *a,cmp); }
