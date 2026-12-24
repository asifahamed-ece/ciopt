// EXPECT f O(log n) | binary search with names b/e/c
int f(int*a,int n,int x){int b=0,e=n; while(b<e){ int c=(b+e)/2; if(a[c]<x) b=c+1; else e=c; } return b;}
