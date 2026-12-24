// EXPECT index O(1) | user function that shadows a libc name
// EXPECT f O(1) | calls the user's O(1) index()
static int index(int r,int c){ return r*8+c; }
int f(int*a){ return a[index(1,2)] + index(0,1);}
