// EXPECT sum O(n) | linear
// EXPECT f O(n^2) | n calls of O(n)
int sum(int*a,int n){int s=0; for(int i=0;i<n;i++) s+=a[i]; return s;}
int f(int*a,int n){int t=0; for(int i=0;i<n;i++) t+=sum(a,n); return t;}
