// EXPECT f O(n^2) | T(n-1)+n
void f(int*a,int n){ if(n<=1) return; for(int i=0;i<n-1;i++) if(a[i]>a[i+1]){int t=a[i];a[i]=a[i+1];a[i+1]=t;} f(a,n-1);}
