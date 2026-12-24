// EXPECT f O(1) | enumerator bound
enum { MAX = 8 };
int f(int*a){int s=0; for(int i=0;i<MAX;i++) s+=a[i]; return s;}
