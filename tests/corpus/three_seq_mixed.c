// EXPECT f O(n^2) | max(n, n^2)
int f(int n){int s=0; for(int i=0;i<n;i++) s++; for(int i=0;i<n;i++) for(int j=0;j<n;j++) s++; return s;}
