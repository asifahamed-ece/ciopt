// EXPECT f O(n) | n*8
int f(int*a,int n){int s=0; for(int i=0;i<n;i++) for(int j=0;j<8;j++) s+=a[i]>>j; return s;}
