// EXPECT f O(n) | list length, compared to literal 0
struct N{struct N*next;int v;};
int f(struct N*h){int s=0; for(struct N*p=h;p!=0;p=p->next) s+=p->v; return s;}
