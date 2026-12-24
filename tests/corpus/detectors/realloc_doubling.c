// EXPECT_PATTERN none
// EXPECT_DEAD 0
int* f(int n){ int*a=NULL; int cap=0; for(int i=0;i<n;i++){ if(i==cap){ cap=cap?cap*2:8; a=realloc(a,cap*sizeof *a); } a[i]=i; } return a; }
