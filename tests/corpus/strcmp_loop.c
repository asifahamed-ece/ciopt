// EXPECT f O(n^2) | n compares of O(m)
#include <string.h>
int f(char**t,const char*k,int n){ for(int i=0;i<n;i++) if(strcmp(t[i],k)==0) return i; return -1;}
