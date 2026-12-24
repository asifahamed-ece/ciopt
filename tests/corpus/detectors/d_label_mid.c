// EXPECT_PATTERN none
// EXPECT_DEAD 1
int f(int n){ if(n) goto fail;
 return 0;
 n=2;
fail:
 puts("x");
 return -1; }
