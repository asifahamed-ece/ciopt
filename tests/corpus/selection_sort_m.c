// EXPECT f O(n^2) | n(n-1)/2, min index is called m
void f(int*a,int n){ for(int i=0;i<n-1;i++){ int m=i; for(int j=i+1;j<n;j++) if(a[j]<a[m]) m=j; int t=a[i];a[i]=a[m];a[m]=t; } }
