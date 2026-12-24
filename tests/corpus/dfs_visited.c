// EXPECT f O(n^2) | each vertex expanded once, n per row
void f(int**g,int*vis,int n,int u){ vis[u]=1; for(int v=0;v<n;v++) if(g[u][v]&&!vis[v]) f(g,vis,n,v); }
