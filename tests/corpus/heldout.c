// EXPECT selsort O(n^2) | n(n-1)/2
// EXPECT heapify O(log n) | sift down, index doubles
// EXPECT heapsort_u O(n log n) | n sift-downs
// EXPECT matvec O(n^2) | n*m
// EXPECT popcount O(1) | 32 iterations
// EXPECT is_pal O(n) | two pointers
// EXPECT pairs_break O(n^2) | worst case no break
// EXPECT dedupe O(n^2) | README example
// EXPECT rev_list O(n) | list
// EXPECT list_len_loop O(n^2) | index-based list access
// EXPECT nth O(n) | list
// EXPECT powmod O(log n) | e >>= 1
// EXPECT ack_like O(2^n) | three calls
// EXPECT tern_search O(log n) | thirds
// EXPECT tree_ins O(n) | height
// EXPECT flood O(n^2) | grid cells visited once; 4 calls
// EXPECT collatz Unknown | unbounded
// EXPECT parse O(n) | nested whiles advance one shared pointer
struct N{struct N*next,*l,*r;int v;};
void selsort(int*a,int n){for(int i=0;i<n-1;i++){int m=i;for(int j=i+1;j<n;j++)if(a[j]<a[m])m=j;int t=a[i];a[i]=a[m];a[m]=t;}}
void heapify(int*a,int n,int i){while(2*i+1<n){int c=2*i+1;if(c+1<n&&a[c+1]>a[c])c++;if(a[i]>=a[c])break;int t=a[i];a[i]=a[c];a[c]=t;i=c;}}
void heapsort_u(int*a,int n){for(int i=n/2-1;i>=0;i--)heapify(a,n,i);for(int e=n-1;e>0;e--){int t=a[0];a[0]=a[e];a[e]=t;heapify(a,e,0);}}
void matvec(double**m,double*v,double*o,int r,int c){for(int i=0;i<r;i++){o[i]=0;for(int j=0;j<c;j++)o[i]+=m[i][j]*v[j];}}
int popcount(unsigned x){int c=0;for(int b=0;b<32;b++)c+=(x>>b)&1;return c;}
int is_pal(const char*s,int n){int i=0,j=n-1;while(i<j){if(s[i++]!=s[j--])return 0;}return 1;}
int pairs_break(int*a,int n){for(int i=0;i<n;i++)for(int j=i+1;j<n;j++)if(a[i]==a[j])return 1;return 0;}
int*dedupe(int*it,int n,int*rs){int*u=malloc(n*sizeof(int));int count=0;for(int i=0;i<n;i++){int f=0;for(int j=0;j<count;j++){if(u[j]==it[i]){f=1;break;}}if(!f)u[count++]=it[i];}*rs=count;return u;}
struct N*rev_list(struct N*h){struct N*p=0;while(h){struct N*x=h->next;h->next=p;p=h;h=x;}return p;}
struct N*nth(struct N*h,int k){while(k-->0&&h)h=h->next;return h;}
int list_len_loop(struct N*h,int n){int s=0;for(int i=0;i<n;i++)s+=nth(h,i)->v;return s;}
long powmod(long b,long e,long m){long r=1;while(e>0){if(e&1)r=r*b%m;b=b*b%m;e>>=1;}return r;}
int ack_like(int n){if(n<3)return 1;return ack_like(n-1)+ack_like(n-2)+ack_like(n-3);}
int tern_search(int*a,int l,int r,int x){while(l<=r){int m1=l+(r-l)/3,m2=r-(r-l)/3;if(a[m1]==x)return m1;if(a[m2]==x)return m2;if(x<a[m1])r=m1-1;else if(x>a[m2])l=m2+1;else{l=m1+1;r=m2-1;}}return -1;}
struct N*tree_ins(struct N*t,int v){if(!t)return mk(v);if(v<t->v)t->l=tree_ins(t->l,v);else t->r=tree_ins(t->r,v);return t;}
void flood(int**g,int r,int c,int n){if(r<0||c<0||r>=n||c>=n||g[r][c]!=1)return;g[r][c]=2;flood(g,r+1,c,n);flood(g,r-1,c,n);flood(g,r,c+1,n);flood(g,r,c-1,n);}
int collatz(long n){int s=0;while(n!=1){n=(n%2)?3*n+1:n/2;s++;}return s;}
int parse(const char*p){int w=0;while(*p){while(*p==' ')p++;if(*p)w++;while(*p&&*p!=' ')p++;}return w;}
