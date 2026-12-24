// EXPECT f O(n) | each node visited once
struct T{struct T*l,*r;int v;};
void f(struct T*t){ if(!t) return; f(t->l); t->v++; f(t->r);}
