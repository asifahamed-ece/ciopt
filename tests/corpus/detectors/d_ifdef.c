// EXPECT_PATTERN none
// EXPECT_DEAD 0
int f(int n){
#ifdef A
 return 1;
#else
 return 2;
#endif
}
