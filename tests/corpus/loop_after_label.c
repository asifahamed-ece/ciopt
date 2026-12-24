// EXPECT f O(n) | first statement after a label
int f(int n){int s=0; if(n<0) goto out;
 s=1;
out:
 for(int i=0;i<n;i++) s++;
 return s;}
