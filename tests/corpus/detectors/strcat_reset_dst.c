// EXPECT_PATTERN none
// EXPECT_DEAD 0
void f(char**w,int n){ for(int i=0;i<n;i++){ char b[64]; b[0]=0; strcat(b,w[i]); puts(b);} }
