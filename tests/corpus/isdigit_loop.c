// EXPECT f O(n) | O(1) call
#include <ctype.h>
int f(const char*s,int n){int c=0; for(int i=0;i<n;i++) if(isdigit(s[i])) c++; return c;}
