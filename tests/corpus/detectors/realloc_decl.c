// EXPECT_PATTERN realloc_in_loop
// EXPECT_DEAD 0
int* f(int n){ int*a=NULL; for(int i=0;i<n;i++){ int*t=realloc(a,(i+1)*sizeof *a); if(!t) return a; a=t; a[i]=i; } return a; }
