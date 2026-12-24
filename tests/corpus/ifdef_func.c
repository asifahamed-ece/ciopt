// EXPECT f O(n) | function inside #ifdef must be analysed
#ifdef FEATURE
int f(int n){int s=0; for(int i=0;i<n;i++) s++; return s;}
#endif
