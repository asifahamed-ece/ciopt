// EXPECT_PATTERN malloc_in_loop
// EXPECT_DEAD 0
void f(int n){ for(int i=0;i<n;i++){ char*p=malloc(64); p[0]=0; free(p);} }
