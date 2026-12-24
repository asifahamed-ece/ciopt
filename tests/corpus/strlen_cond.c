// EXPECT f O(n^2) | strlen evaluated each iteration
#include <string.h>
int f(const char*s){int c=0; for(size_t i=0;i<strlen(s);i++) c+=s[i]=='a'; return c;}
