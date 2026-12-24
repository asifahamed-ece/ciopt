// EXPECT_PATTERN none
// EXPECT_DEAD 0
int f(int n){ if(n) goto fail;
 return 0;
fail:
 puts("x");
 return -1; }
