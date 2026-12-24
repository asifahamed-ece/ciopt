// EXPECT f O(n) | amortised: inner while advances l at most n times in total
int f(int*a,int n,int t){int l=0,s=0,b=0; for(int r=0;r<n;r++){ s+=a[r]; while(s>t){ s-=a[l]; l++; } if(r-l+1>b) b=r-l+1; } return b;}
