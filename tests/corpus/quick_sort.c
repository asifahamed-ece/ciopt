// EXPECT part O(n) | linear
// EXPECT qs O(n^2) | worst case T(n-1)+n
static int part(int*a,int l,int h){ int p=a[h],i=l; for(int j=l;j<h;j++) if(a[j]<p){ int t=a[i];a[i]=a[j];a[j]=t;i++; } int t=a[i];a[i]=a[h];a[h]=t; return i; }
void qs(int*a,int l,int h){ if(l>=h) return; int p=part(a,l,h); qs(a,l,p-1); qs(a,p+1,h); }
