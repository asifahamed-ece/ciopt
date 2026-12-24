// EXPECT f O(n) | n constant-size prints
#include <stdio.h>
void f(int*a,int n){ for(int i=0;i<n;i++) printf("%d\n",a[i]); }
