// EXPECT f O(n) | n/k <= n
int f(int n,int k){int s=0; for(int i=0;i<n;i+=k) s++; return s;}
