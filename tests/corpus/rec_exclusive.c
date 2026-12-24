// EXPECT f O(n) | two call sites, exclusive branches, one executed
int f(int n){ if(n<=0) return 0; if(n&1) return f(n-1); else return f(n-2);}
