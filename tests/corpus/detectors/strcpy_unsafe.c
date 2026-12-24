// EXPECT_PATTERN unsafe_strcpy
// EXPECT_DEAD 0
void f(char*d,char*s){ strcpy(d,s); }
