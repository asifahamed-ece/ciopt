// EXPECT f O(n^2) | strlen evaluated each iteration
#include <string.h>
int f(const char*s){size_t i=0; while(i<strlen(s)) i++; return (int)i;}
