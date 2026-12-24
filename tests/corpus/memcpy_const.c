// EXPECT f O(1) | constant size
#include <string.h>
void f(int*d,const int*s){ memcpy(d,s,16); }
