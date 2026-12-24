// EXPECT f O(1) | N is a macro literal
#define N 64
int f(int*a){int s=0; for(int i=0;i<N;i++) s+=a[i]; return s;}
