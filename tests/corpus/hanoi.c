// EXPECT f O(2^n) | 2T(n-1)+1
void f(int n,int a,int b,int c){ if(n==0) return; f(n-1,a,c,b); f(n-1,c,b,a);}
