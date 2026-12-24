// EXPECT f O(n) | product is a value, not an index
double f(double*a,double*b,int n){double s=0; for(int i=0;i<n;i++) s+=a[i]*b[i]; return s;}
