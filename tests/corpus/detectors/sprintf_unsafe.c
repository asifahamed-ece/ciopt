// EXPECT_PATTERN unsafe_sprintf
// EXPECT_DEAD 0
void f(char*d,char*s){ sprintf(d,"%s",s); }
