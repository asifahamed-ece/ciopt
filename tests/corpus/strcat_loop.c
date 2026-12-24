// EXPECT f O(n^2) | rescans growing dst
#include <string.h>
void f(char*d,char**w,int n){ d[0]=0; for(int i=0;i<n;i++) strcat(d,w[i]); }
