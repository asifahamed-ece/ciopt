// EXPECT f O(n) | hash accumulator
unsigned f(const char*s,int n){unsigned h=0; for(int i=0;i<n;i++){ h = h<<5; h^=s[i]; } return h;}
