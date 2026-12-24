// EXPECT f O(log n) | T(n/2)+1
int f(int*a,int l,int h,int x){ if(l>h) return -1; int m=l+(h-l)/2; if(a[m]==x) return m; if(a[m]<x) return f(a,m+1,h,x); return f(a,l,m-1,x);}
