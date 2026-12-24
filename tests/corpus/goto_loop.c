// EXPECT f O(n) | backward goto
int f(int n){int i=0;
again:
 if(i<n){ i++; goto again; }
 return i;}
