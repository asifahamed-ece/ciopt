// EXPECT f O(n!) | n calls at each level, permutations
void f(int*a,int k,int n){ if(k==n) return; for(int i=k;i<n;i++){ int t=a[k];a[k]=a[i];a[i]=t; f(a,k+1,n); t=a[k];a[k]=a[i];a[i]=t; } }
