// EXPECT f O(n^k) | n^4
int f(int n){int s=0; for(int i=0;i<n;i++) for(int j=0;j<n;j++) for(int k=0;k<n;k++) for(int l=0;l<n;l++) s++; return s;}
