// EXPECT f O(n) | 2T(n/2)+1
int f(int*a,int l,int h){ if(h-l==1) return a[l]; int m=(l+h)/2; return f(a,l,m)+f(a,m,h);}
