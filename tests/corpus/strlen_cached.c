// EXPECT f O(n) | strlen once in init
#include <string.h>
int f(const char*s){int c=0; for(size_t i=0,n=strlen(s);i<n;i++) c+=s[i]=='a'; return c;}
