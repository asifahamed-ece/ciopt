// EXPECT f O(n) | ring buffer walk with modulo
int f(int*a,int n,int s){int c=0,i=s; do { c+=a[i]; i=(i+1)%n; } while(i!=s); return c;}
