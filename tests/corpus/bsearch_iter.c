// EXPECT f O(log n) | binary search
int f(int*a,int n,int x){int lo=0,hi=n-1; while(lo<=hi){ int mid=lo+(hi-lo)/2; if(a[mid]==x) return mid; if(a[mid]<x) lo=mid+1; else hi=mid-1; } return -1;}
