// EXPECT fib O(2^n) | fib
// EXPECT f O(2^n) | dominated by fib
int fib(int n){ if(n<2) return n; return fib(n-1)+fib(n-2);}
void f(int*a,int n){ for(int i=0;i<n;i++) a[i]=fib(i); }
