// EXPECT f O(n^3) | n^2 log n; no class, next upper bound is n^3
int f(int n){int s=0; for(int i=0;i<n;i++) for(int j=0;j<n;j++) for(int k=1;k<n;k*=2) s++; return s;}
