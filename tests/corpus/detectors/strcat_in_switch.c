// EXPECT_PATTERN strcat_in_loop
// EXPECT_DEAD 0
void f(char*d,char*w,int n){ for(int i=0;i<n;i++) switch(i&1){ case 0: strcat(d,w); break; } }
