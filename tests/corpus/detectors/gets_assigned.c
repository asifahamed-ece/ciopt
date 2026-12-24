// EXPECT_PATTERN unsafe_gets
// EXPECT_DEAD 0
void f(char*b){ char*p=gets(b); puts(p); }
