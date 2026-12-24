// EXPECT_PATTERN strlen_in_loop_condition
// EXPECT_DEAD 0
int f(char*s){ size_t i=0; while(i<strlen(s)) i++; return i; }
