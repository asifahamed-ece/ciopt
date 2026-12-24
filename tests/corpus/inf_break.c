// EXPECT f O(n) | breaks at i>=n
int f(int n){int i=0; for(;;){ if(i>=n) break; i++; } return i;}
