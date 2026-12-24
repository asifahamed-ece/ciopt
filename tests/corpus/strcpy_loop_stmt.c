// EXPECT f O(n^2) | n copies of O(m)
#include <string.h>
void f(char**d,char**s,int n){ for(int i=0;i<n;i++) strcpy(d[i],s[i]); }
