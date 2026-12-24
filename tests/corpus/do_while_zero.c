// EXPECT f O(1) | do{}while(0) macro idiom
int f(int x){ do { x++; } while(0); return x;}
