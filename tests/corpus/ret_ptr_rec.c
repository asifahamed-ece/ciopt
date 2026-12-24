// EXPECT f O(n) | recursive pointer-returning
struct N{struct N*next;};
struct N *f(struct N*h){ if(!h||!h->next) return h; return f(h->next);}
