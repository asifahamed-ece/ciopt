// EXPECT f O(n) | list length
struct N{struct N*next;int v;};
int f(struct N*h){int s=0; for(struct N*p=h;p!=NULL;p=p->next) s+=p->v; return s;}
