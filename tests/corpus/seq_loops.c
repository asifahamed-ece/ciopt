// EXPECT f O(n) | n + n
void f(int*a,int n){
 for(int i=0;i<n;i++) a[i]=0;
 for(int j=0;j<n;j++) a[j]+=1;
}
