// EXPECT_PATTERN none
// EXPECT_DEAD 0
struct S{char*(*gets)(char*);};
void f(struct S*s,char*b){ s->gets(b); }
