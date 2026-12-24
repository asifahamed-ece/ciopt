// EXPECT f O(1) | loop after return never runs
int f(int n){ return n; for(int i=0;i<n;i++) n++; return n;}
