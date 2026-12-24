// EXPECT f O(log n) | i += i doubles
int f(int n){int s=0; for(int i=1;i<n;i+=i) s++; return s;}
