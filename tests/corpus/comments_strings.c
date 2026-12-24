// EXPECT f O(1) | loops only in comment and string
/* for(int i=0;i<n;i++) for(;;) strcat(a,b); */
const char*f(void){ // while(1) gets(x);
 return "for(int i=0;i<n;i++) strcat(a,b); gets(x);";}
