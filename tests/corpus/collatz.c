// EXPECT f Unknown | no known bound
int f(long n){int s=0; while(n!=1){ n=(n%2)?3*n+1:n/2; s++; } return s;}
