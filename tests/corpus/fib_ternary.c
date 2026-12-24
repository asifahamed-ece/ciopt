// EXPECT f O(2^n) | same, ternary
int f(int n){ return n<2 ? n : f(n-1)+f(n-2);}
