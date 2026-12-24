// EXPECT flatten O(n^2) | output index only moves on, but j restarts
// EXPECT uart_write O(n) | waits for a flag per byte
// EXPECT main_loop O(1) | runs forever; one pass is constant
// EXPECT crc8 O(n) | eight fixed steps per byte
// EXPECT fenwick O(log n) | moves by the lowest set bit
// EXPECT permute O(n!) | swaps and recurses in a loop
// EXPECT coins O(2^n) | two branches, one subtracts a variable
// EXPECT queens O(n!) | marks are undone, so this is backtracking
// EXPECT tree_sum O(n) | passes depth + 1 along
// EXPECT rgb O(1) | fixed 16 by 16
// EXPECT retry O(1) | at most five attempts
// EXPECT partition O(n) | both inner loops carry on
// EXPECT cmd O(1) | compares with literals
// EXPECT wait_tx O(1) | polls a register until a deadline
// EXPECT pop_all O(n) | each pass removes one node
// EXPECT read_line O(n) | one call per byte
// EXPECT walk_ast Unknown | recursion through a table, nothing to go by
// EXPECT i2c_send O(n) | polls register macros with a timeout for every byte
// EXPECT drain O(n) | counts a global down
// EXPECT hoare O(n^2) | two different split points
struct T { struct T *l, *r; int v; };
void flatten(int **m, int *out, int n) { int k = 0; for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) out[k++] = m[i][j]; }
void uart_write(const char *s, int n) { for (int i = 0; i < n; i++) { while (!(USART1->SR & 0x80)); USART1->DR = s[i]; } }
void main_loop(void) { init(); while (1) { toggle(); delay(10); } }
unsigned char crc8(const unsigned char *p, int n) { unsigned char c = 0; while (n--) { c ^= *p++; for (int b = 0; b < 8; b++) c = (c & 0x80) ? (c << 1) ^ 7 : c << 1; } return c; }
int fenwick(int *t, int i) { int s = 0; for (; i > 0; i -= i & -i) s += t[i]; return s; }
void permute(int *a, int k, int n) { if (k == n) { visit(a); return; } for (int i = k; i < n; i++) { swap(a, i, k); permute(a, k + 1, n); swap(a, i, k); } }
int coins(int *c, int n, int left) { if (left == 0) return 1; if (n == 0 || left < 0) return 0; return coins(c, n, left - c[n - 1]) + coins(c, n - 1, left); }
int queens(int *used, int row, int n) { if (row == n) return 1; int s = 0; for (int i = 0; i < n; i++) { if (used[i]) continue; used[i] = 1; s += queens(used, row + 1, n); used[i] = 0; } return s; }
int tree_sum(struct T *t, int depth) { if (!t) return 0; return t->v * depth + tree_sum(t->l, depth + 1) + tree_sum(t->r, depth + 1); }
void rgb(int *p) { for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) p[y * 16 + x] = 0; }
int retry(void) { int tries = 5; while (tries--) { if (send()) return 0; } return -1; }
int partition(int *a, int n) { int p = a[0], i = 0, j = n - 1; while (i < j) { while (i < j && a[j] >= p) j--; while (i < j && a[i] <= p) i++; if (i < j) { int t = a[i]; a[i] = a[j]; a[j] = t; } } return i; }
int cmd(const char *s) { if (strcmp(s, "on") == 0) return 1; if (strcmp(s, "off") == 0) return 0; return -1; }
void hoare(int *a, int lo, int hi) { int i = lo, j = hi, p = a[lo]; while (i <= j) { while (a[i] < p) i++; while (a[j] > p) j--; if (i <= j) { int t = a[i]; a[i++] = a[j]; a[j--] = t; } } if (lo < j) hoare(a, lo, j); if (i < hi) hoare(a, i, hi); }
int wait_tx(unsigned *flags) { unsigned start = now(); for (;;) { unsigned f = I2C1->ISR; if (f & 2) { *flags = f; return 1; } if ((now() - start) > 1000) return 0; } }
void pop_all(struct T *q) { while (q->l) { struct T *x = q->l; q->l = x->l; } }
int read_line(char *b) { int c, i = 0; while ((c = getchar()) != EOF && c != 10) b[i++] = c; return i; }
void walk_ast(void *n) { for (int i = 0; i < count(n); i++) walk_ast(child(n, i)); }
int i2c_send(const char *d, int len) { unsigned start; for (int i = 0; i < len; i++) { start = now(); for (;;) { if (I2C1_SR1 & 4) { I2C1_SR1 &= ~4; I2C1_CR1 |= 2; return 0; } if (I2C1_SR1 & 128) break; if ((now() - start) > 1000) return 0; } I2C1_DR = d[i]; } return 1; }
void drain(void) { while (g_pending > 0) { g_pending--; } }
