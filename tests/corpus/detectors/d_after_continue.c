// EXPECT_PATTERN none
// EXPECT_DEAD 1
int f(int n){ while(n--){ continue; n--; } return n; }
