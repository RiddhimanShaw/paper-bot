#define MAXTOK 1000000
/* Small JSON reader: tokens contain source spans and the next sibling index. */
typedef struct { int a,b,next; } Token;
static char json[12000000]; static Token tok[MAXTOK]; static int p,nt;
static void ws(void) { while(isspace((unsigned char)json[p])) p++; }
static int parse(void) {
    ws(); if(nt>=MAXTOK-1 || !json[p]) return -1;
    int k=++nt; tok[k].a=p; char c=json[p++];
    if(c=='[' || c=='{') {
        char end=c=='['?']':'}'; ws();
        while(json[p] && json[p]!=end) {
            if(json[p]==',' || json[p]==':') { p++; ws(); continue; }
            if(parse()<0) return -1;
            ws();
        }
        if(json[p]!=end) return -1;
        p++;
    } else if(c=='"') {
        while(json[p] && json[p]!='"') { if(json[p]=='\\' && json[p+1]) p++; p++; }
        if(!json[p]) return -1;
        p++;
    } else {
        while(json[p] && !strchr(",]}: \r\n\t",json[p])) p++;
    }
    tok[k].b=p; tok[k].next=nt+1; return k;
}
static int eq(int k,const char *s) {
    int a=tok[k].a,b=tok[k].b;
    if(json[a]=='"') { a++; b--; }
    return b-a==(int)strlen(s) && !strncmp(json+a,s,b-a);
}
static int field(int k,const char *s) {
    for(int j=k+1;j<tok[k].next;) {
        int v=tok[j].next;
        if(v>=tok[k].next) return 0;
        if(eq(j,s)) return v;
        j=tok[v].next;
    }
    return 0;
}
static double number(int k) { return k?atof(json+tok[k].a+(json[tok[k].a]=='"')):0; }

static int jcopy(int k,char *out,size_t cap) {
 if(!k || !cap) return 0;
 int a=tok[k].a,b=tok[k].b;
 if(json[a]=='"') { a++; b--; }
 if(b<a || (size_t)(b-a)>=cap) return 0;
 memcpy(out,json+a,b-a); out[b-a]=0; return 1;
}
