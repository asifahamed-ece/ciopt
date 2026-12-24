// EXPECT f O(n) | linear recursion
int f(int n,int a){ if(n==0) return a; return f(n-1,a+n);}
