// EXPECT f O(n) | list length
struct N{struct N*next;int v;};
int f(struct N*h){int s=0; while(h){ s+=h->v; h=h->next; } return s;}
