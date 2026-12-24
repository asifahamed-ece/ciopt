// EXPECT f O(n) | each node visited once; calls in initialisers
struct T{struct T*l,*r;};
int f(struct T*t){ if(!t) return 0; int a=f(t->l); int b=f(t->r); return (a>b?a:b)+1;}
