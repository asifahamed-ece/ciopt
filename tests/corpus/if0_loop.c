// EXPECT f O(1) | if(0) body never runs
int f(int n){int s=0; if(0){ for(int i=0;i<n;i++) s++; } return s;}
