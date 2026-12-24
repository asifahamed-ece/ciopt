// EXPECT f O(log n) | T(n>>1)+1
int f(int n){ if(n==0) return 0; return 1+f(n>>1);}
