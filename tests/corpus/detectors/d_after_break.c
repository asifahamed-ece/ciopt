// EXPECT_PATTERN none
// EXPECT_DEAD 1
int f(int n){ while(n){ break; n--; } return n; }
