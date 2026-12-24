// EXPECT f O(n) | loop hidden in macro
#define FOR(i,n) for(int i=0;i<(n);i++)
int f(int n){int s=0; FOR(i,n){ s+=i; } return s;}
