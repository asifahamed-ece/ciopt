// EXPECT f O(n) | N is a parameter, not a macro
int f(int*a,int N){int s=0; for(int i=0;i<N;i++) s+=a[i]; return s;}
