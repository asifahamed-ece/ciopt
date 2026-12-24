// EXPECT f O(n) | i and j step together
void f(char*s,int n){ int i,j; for(i=0,j=n-1;i<j;i++,j--){ char t=s[i]; s[i]=s[j]; s[j]=t; } }
