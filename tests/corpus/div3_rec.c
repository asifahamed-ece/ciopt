// EXPECT f O(log n) | T(n/3)+1
int f(int n){ if(n==0) return 0; return 1+f(n/3);}
