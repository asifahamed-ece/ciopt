// EXPECT f O(n) | sqrt(n); no class, n is the next upper bound
int f(int n){ for(int i=2;i*i<=n;i++) if(n%i==0) return 0; return 1;}
