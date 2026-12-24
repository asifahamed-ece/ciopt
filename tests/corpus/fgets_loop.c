// EXPECT f O(n) | total input size n, fixed buffer
#include <stdio.h>
int f(FILE*fp){char b[64]; int c=0; while(fgets(b,sizeof b,fp)) c++; return c;}
