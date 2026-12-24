// EXPECT f O(n^2) | pairs
int f(const char*s){int n=0; for(const char*p=s;*p;p++) for(const char*q=p;*q;q++) if(*p==*q) n++; return n;}
