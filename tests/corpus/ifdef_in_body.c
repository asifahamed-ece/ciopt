// EXPECT f O(n) | loop inside #if in a body
int f(int n){int s=0;
#if USE
 for(int i=0;i<n;i++) s++;
#endif
 return s;}
