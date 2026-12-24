// EXPECT f O(n) | breaks at i>=n
int f(int n){int i=0; while(1){ if(i>=n) break; i++; } return i;}
