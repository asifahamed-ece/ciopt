// EXPECT f O(2^n) | two calls, n-1 and n-2
int f(int n){ if(n<2) return n; return f(n-1)+f(n-2);}
