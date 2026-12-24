// EXPECT_PATTERN none
// EXPECT_DEAD 1
int f(int n){ switch(n){ case 1: return 1; n++; case 2: return 2; } return 0; }
