// EXPECT f O(log n) | halving by shift
int f(unsigned n){int s=0; while(n){ s+=n&1; n>>=1; } return s;}
