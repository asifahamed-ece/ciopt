// EXPECT f O(n) | strlen in second declarator
#include <string.h>
int f(const char*s){ int a=0, n=strlen(s); return a+n;}
