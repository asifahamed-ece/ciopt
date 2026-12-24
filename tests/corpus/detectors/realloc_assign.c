// EXPECT_PATTERN realloc_in_loop
// EXPECT_DEAD 0
int* f(int n){ int*a=NULL; for(int i=0;i<n;i++){ a=realloc(a,(i+1)*sizeof *a); a[i]=i; } return a; }
