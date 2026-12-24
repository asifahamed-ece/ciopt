// EXPECT msort O(n log n) | 2T(n/2)+n, merge loop inline
void msort(int*a,int*t,int l,int h){ if(h-l<2) return; int m=(l+h)/2; msort(a,t,l,m); msort(a,t,m,h); int i=l,j=m; for(int k=l;k<h;k++){ if(j>=h||(i<m&&a[i]<a[j])) t[k]=a[i++]; else t[k]=a[j++]; } for(int k=l;k<h;k++) a[k]=t[k]; }
