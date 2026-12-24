// EXPECT_PATTERN unsafe_gets
// EXPECT_DEAD 0
void f(char*b){ if(gets(b)!=NULL) puts(b); }
