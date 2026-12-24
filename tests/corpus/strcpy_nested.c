// EXPECT f O(n^3) | n*n*m
#include <string.h>
void f(char***d,char**s,int n){ for(int i=0;i<n;i++) for(int j=0;j<n;j++) strcpy(d[i][j],s[j]); }
