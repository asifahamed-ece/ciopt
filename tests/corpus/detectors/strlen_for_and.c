// EXPECT_PATTERN strlen_in_loop_condition
// EXPECT_DEAD 0
int f(char*s){ int c=0; for(size_t i=0;i<strlen(s)&&s[i]!='x';i++) c++; return c; }
