// EXPECT f O(1) | array of fixed size
int f(void){int a[16]={0}; int s=0;
 for(unsigned i=0;i<sizeof(a)/sizeof(a[0]);i++) s+=a[i];
 return s;}
