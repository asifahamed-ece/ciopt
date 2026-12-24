// EXPECT sum O(n) | linear
// EXPECT f O(n) | one O(n) call
int sum(int*a,int n){int s=0; for(int i=0;i<n;i++) s+=a[i]; return s;}
int f(int*a,int n){ return sum(a,n)+1;}
