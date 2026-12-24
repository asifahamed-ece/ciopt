// EXPECT f O(n^2) | loop inside a switch inside a loop
int f(int n,int*a){int s=0; for(int i=0;i<n;i++){ switch(a[i]){ case 1: for(int j=0;j<n;j++) s++; break; default: break; } } return s;}
