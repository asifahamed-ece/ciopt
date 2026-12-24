// EXPECT f O(n^2) | call in declaration initialiser
#include <string.h>
size_t f(char**s,int n){size_t t=0; for(int i=0;i<n;i++){ size_t l=strlen(s[i]); t+=l; } return t;}
