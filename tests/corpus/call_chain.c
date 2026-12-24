// EXPECT a O(n) | leaf
// EXPECT b O(n^2) | n*a
// EXPECT d O(n^3) | n*b; callee defined after caller
void b(int n);
void d(int n){ for(int i=0;i<n;i++) b(n); }
void b(int n){ for(int i=0;i<n;i++) a(n); }
void a(int n){ volatile int x=0; for(int i=0;i<n;i++) x++; }
