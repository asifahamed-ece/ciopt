// EXPECT f O(log n) | halving by shift
int f(int n){int s=0; for(int i=n;i>0;i>>=1) s++; return s;}
