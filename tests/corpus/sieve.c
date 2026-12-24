// EXPECT f O(n log n) | harmonic sum n log n (n loglog n with primes); O(n^2) acceptable as loose bound
void f(char*c,int n){ for(int i=2;i<n;i++) for(int j=i;j<n;j+=i) c[j]++; }
