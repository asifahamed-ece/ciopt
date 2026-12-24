// EXPECT f O(n) | r = r*i is an accumulator
long f(int n){long r=1; for(int i=2;i<=n;i++) r=r*i; return r;}
