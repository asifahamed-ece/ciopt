// EXPECT f O(n) | inside extern "C" block
#ifdef __cplusplus
extern "C" {
#endif
int f(int n){int s=0; for(int i=0;i<n;i++) s++; return s;}
#ifdef __cplusplus
}
#endif
