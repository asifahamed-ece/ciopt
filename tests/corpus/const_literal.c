// EXPECT f O(1) | 10 iterations
int f(int*a){int s=0; for(int i=0;i<10;i++) s+=a[i]; return s;}
