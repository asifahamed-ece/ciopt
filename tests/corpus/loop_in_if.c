// EXPECT f O(n^2) | worst branch
int f(int n,int c){int s=0; if(c){ for(int i=0;i<n;i++) for(int j=0;j<n;j++) s++; } else { for(int i=0;i<n;i++) s++; } return s;}
