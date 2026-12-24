// EXPECT f O(n) | height; n when degenerate; one call per path
struct T{struct T*l,*r;int v;};
struct T* f(struct T*t,int x){ if(!t||t->v==x) return t; if(x<t->v) return f(t->l,x); return f(t->r,x);}
