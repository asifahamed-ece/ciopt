// EXPECT f O(n) | 'end = p' names look like binary search
int f(const char*s,int n){ int end=0; for(int p=0;p<n;p++){ if(s[p]!=' ') end = p; } return end;}
