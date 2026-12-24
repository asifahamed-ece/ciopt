// EXPECT f O(n) | log^2 n; no class, next upper bound is n
int f(int n){int s=0; for(int i=1;i<n;i*=2) for(int j=1;j<n;j*=2) s++; return s;}
