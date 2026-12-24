// EXPECT f O(n^2) | each cell coloured once
void f(int**g,int r,int c,int n){ if(r<0||c<0||r>=n||c>=n||g[r][c]!=1) return; g[r][c]=2; f(g,r+1,c,n); f(g,r-1,c,n); f(g,r,c+1,n); f(g,r,c-1,n); }
