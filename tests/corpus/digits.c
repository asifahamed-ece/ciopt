// EXPECT f O(log n) | divide by 10
int f(int n){int d=0; do { d++; n/=10; } while(n); return d;}
