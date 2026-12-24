// EXPECT_PATTERN strcat_in_loop
// EXPECT_DEAD 0
void f(char*d,char**w,int n){ char*p; for(int i=0;i<n;i++) p=strcat(d,w[i]); }
