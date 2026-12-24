// EXPECT fib O(2^n) | fib
// EXPECT f O(2^n) | 2^n*n^2 is still the exponential class
int fib(int n){ if(n<2) return n; return fib(n-1)+fib(n-2);}
void f(int*a,int n){ for(int i=0;i<n;i++) for(int j=0;j<n;j++) a[i]+=fib(j); }
