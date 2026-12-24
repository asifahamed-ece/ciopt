// EXPECT f O(n^2) | n*m; two sizes, quadratic class
int f(int**a,int n,int m){int s=0; for(int i=0;i<n;i++) for(int j=0;j<m;j++) s+=a[i][j]; return s;}
