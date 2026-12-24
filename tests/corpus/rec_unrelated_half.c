// EXPECT f O(n) | n/2 is unrelated to the recursion argument
int f(int n,int k){ if(n==0) return 0; int q=k/2; return q+f(n-1,k);}
