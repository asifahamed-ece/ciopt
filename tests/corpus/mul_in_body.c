// EXPECT f O(n) | p*=2 is an accumulator, not the loop variable
unsigned f(int n){unsigned p=1; for(int i=0;i<n;i++) p*=2; return p;}
