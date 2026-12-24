// EXPECT_PATTERN missing_null_check
// EXPECT_DEAD 0
int* f(int n){ int*a=malloc(n*sizeof *a); a[0]=1; return a; }
