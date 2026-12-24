// EXPECT f O(n) | call under a cast
#include <string.h>
int f(const char*s){ return (int)strlen(s);}
