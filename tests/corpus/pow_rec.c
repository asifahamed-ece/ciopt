// EXPECT f O(log n) | T(n/2)+1
long f(long b,int e){ if(e==0) return 1; long h=f(b,e/2); return e%2? h*h*b : h*h;}
