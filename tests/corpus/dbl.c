// EXPECT f O(log n) | doubling
int f(int n){int s=0; for(int i=1;i<n;i*=2) s++; return s;}
