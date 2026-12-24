// EXPECT f O(log n) | halving
int f(int n){int s=0; for(int i=n;i>0;i/=2) s++; return s;}
