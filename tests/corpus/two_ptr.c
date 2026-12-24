// EXPECT f O(n) | i+j moves monotonically
int f(int*a,int n,int t){int i=0,j=n-1; while(i<j){ int s=a[i]+a[j]; if(s==t) return 1; if(s<t) i++; else j--; } return 0;}
