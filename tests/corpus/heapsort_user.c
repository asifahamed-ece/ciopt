// EXPECT sift O(log n) | child index 2i+1
// EXPECT hs O(n log n) | n sifts
void sift(int*a,int n,int i){ while(2*i+1<n){ int c=2*i+1; if(c+1<n&&a[c+1]>a[c]) c++; if(a[i]>=a[c]) break; int t=a[i];a[i]=a[c];a[c]=t; i=c; } }
void hs(int*a,int n){ for(int i=n/2-1;i>=0;i--) sift(a,n,i); for(int e=n-1;e>0;e--){ int t=a[0];a[0]=a[e];a[e]=t; sift(a,e,0); } }
