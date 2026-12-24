// EXPECT merge O(n) | linear merge
// EXPECT msort O(n log n) | 2T(n/2)+n
static void merge(int*a,int*t,int l,int m,int h){ int i=l,j=m,k=l; while(i<m&&j<h) t[k++]=a[i]<a[j]?a[i++]:a[j++]; while(i<m) t[k++]=a[i++]; while(j<h) t[k++]=a[j++]; for(k=l;k<h;k++) a[k]=t[k]; }
void msort(int*a,int*t,int l,int h){ if(h-l<2) return; int m=(l+h)/2; msort(a,t,l,m); msort(a,t,m,h); merge(a,t,l,m,h); }
