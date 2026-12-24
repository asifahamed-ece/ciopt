// EXPECT f O(n) | memoised: each n computed once
long f(int n,long*m){ if(n<2) return n; if(m[n]) return m[n]; return m[n]=f(n-1,m)+f(n-2,m);}
