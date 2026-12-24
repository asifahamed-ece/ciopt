// EXPECT f O(n) | division of an unrelated value
void f(int*a,int n){ int x=0; for(int i=0;i<n;i++){ x=a[i]/2; a[i]=x; } }
