// EXPECT_PATTERN strcat_in_loop
// EXPECT_DEAD 0
void f(char*d,char**w,int n){ for(int i=0;i<n;i++){ if(w[i]) strcat(d,w[i]); } }
