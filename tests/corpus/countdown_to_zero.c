// EXPECT f O(n) | i from n-1 down to 0
int f(int*a,int n){int s=0; for(int i=n-1;i>=0;i--) s+=a[i]; return s;}
