// EXPECT f O(n^2) | worst case inner while runs i times
void f(int*a,int n){ for(int i=1;i<n;i++){ int k=a[i]; int j=i-1; while(j>=0 && a[j]>k){ a[j+1]=a[j]; j--; } a[j+1]=k; } }
