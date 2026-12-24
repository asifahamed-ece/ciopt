// EXPECT f O(n) | worst case arm
int f(int n,int c){int s=0; switch(c){ case 0: for(int i=0;i<n;i++) s++; break; default: s=1; } return s;}
