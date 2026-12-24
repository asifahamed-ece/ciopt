// EXPECT f O(n^2) | n * n, both down-counting
int f(int*a,int n){int s=0; for(int i=n;i>0;i--) for(int j=i;j>0;j--) s+=a[j-1]; return s;}
