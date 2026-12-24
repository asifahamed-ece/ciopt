// EXPECT get O(1) | constant
// EXPECT f O(n) | n*1
static int get(int*a,int i){ return a[i]; }
int f(int*a,int n){int s=0; for(int i=0;i<n;i++) s+=get(a,i); return s;}
