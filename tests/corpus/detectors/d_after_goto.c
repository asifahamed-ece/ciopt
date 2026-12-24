// EXPECT_PATTERN none
// EXPECT_DEAD 1
int f(int n){ goto out; n++; out: return n; }
