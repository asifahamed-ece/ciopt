// EXPECT f O(n) | K&R definition
int f(a,n) int *a; int n; { int s=0,i; for(i=0;i<n;i++) s+=a[i]; return s; }
