// EXPECT f O(1) | literal expression
int f(int*a){int s=0; for(int i=0;i<4*4;i++) s+=a[i]; return s;}
