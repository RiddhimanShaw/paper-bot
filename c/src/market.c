static long long interval_ms(void) {
 const char *s=cfg.binance.interval; char *end; long v=strtol(s,&end,10);
 if(v<1 || !*end || end[1]) return 0;
 long long unit=*end=='m'?60000:*end=='h'?3600000:*end=='d'?86400000:*end=='w'?604800000:0;
 return unit*v;
}
static int safe_symbol(const char *s) {
 size_t len=strlen(s); if(!len || len>=32) return 0;
 for(size_t i=0;i<len;i++) if(!isalnum((unsigned char)s[i]) || islower((unsigned char)s[i])) return 0;
 return 1;
}
static int request(const char *path) {
 const char *base=cfg.binance.base_url;
 if(strncmp(base,"https://",8) && strncmp(base,"http://",7)) return 0;
 for(const char *c=base;*c;c++) if(!isalnum((unsigned char)*c) && !strchr(":/._-",*c)) return 0;
 for(const char *c=path;*c;c++) if(!isalnum((unsigned char)*c) && !strchr("/?&=._-",*c)) return 0;
 char cmd[STR+1024];
 if(snprintf(cmd,sizeof cmd,"/usr/bin/curl -fsS --retry 3 --max-time 30 '%s%s'",base,path)>=(int)sizeof cmd) return 0;
 FILE *f=popen(cmd,"r"); if(!f) return 0;
 size_t len=fread(json,1,sizeof json-1,f); int rc=pclose(f); json[len]=0;
 if(rc || !len || len==sizeof json-1) { fprintf(stderr,"Public market request failed.\n"); return 0; }
 p=nt=0; return parse()==1;
}
static int listed(const char list[][32],int count,const char *sym) {
 for(int i=0;i<count;i++) if(!strcmp(list[i],sym)) return 1;
 return 0;
}
typedef struct { char sym[32]; double vol,score; int ok; } Asset;
static Asset assets[MAXSYM]; static int na;
static int volume_order(const void *a,const void *b) {
 double x=((const Asset*)a)->vol,y=((const Asset*)b)->vol; return x>y?-1:x<y;
}
static int score_order(const void *a,const void *b) {
 double x=((const Asset*)a)->score,y=((const Asset*)b)->score; return x>y?-1:x<y;
}
static int universe(int refresh) {
 char cached[MAXSYM*33+2],stamp[64]; na=0;
 if(!refresh && state_get("universe_at",stamp,sizeof stamp) && state_get("universe",cached,sizeof cached) &&
    time(NULL)-atoll(stamp)<cfg.binance.universe_refresh_minutes*60LL) {
  char *save=NULL;
  for(char *s=strtok_r(cached,",",&save);s && na<MAXSYM;s=strtok_r(NULL,",",&save))
   if(safe_symbol(s)) snprintf(assets[na++].sym,32,"%s",s);
  if(na) return na;
 }
 if(!request("/fapi/v1/exchangeInfo")) return 0;
 int arr=field(1,"symbols"); if(!arr) return 0;
 for(int k=arr+1;k<tok[arr].next && na<MAXSYM;k=tok[k].next) {
  int s=field(k,"symbol"); char sym[32];
  if(!jcopy(s,sym,sizeof sym) || !safe_symbol(sym) || !eq(field(k,"quoteAsset"),cfg.binance.quote_asset) ||
     !eq(field(k,"contractType"),"PERPETUAL") || !eq(field(k,"status"),"TRADING") ||
     listed(cfg.binance.deny,cfg.binance.nd,sym)) continue;
  if(cfg.binance.na && !listed(cfg.binance.allow,cfg.binance.na,sym)) continue;
  assets[na]=(Asset){0}; strcpy(assets[na++].sym,sym);
 }
 if(cfg.binance.na) {
  Asset ordered[MAXSYM]; int count=0;
  for(int j=0;j<cfg.binance.na;j++) for(int k=0;k<na;k++)
   if(!strcmp(cfg.binance.allow[j],assets[k].sym)) { ordered[count++]=assets[k]; break; }
  memcpy(assets,ordered,count*sizeof *assets); na=count;
 } else {
  if(!request("/fapi/v1/ticker/24hr")) return 0;
  for(int k=2;k<tok[1].next;k=tok[k].next) {
   int s=field(k,"symbol"); for(int j=0;j<na;j++) if(eq(s,assets[j].sym)) {
    assets[j].vol=number(field(k,"quoteVolume")); break;
   }
  }
  qsort(assets,na,sizeof *assets,volume_order);
 }
 if(na>cfg.binance.universe_size) na=cfg.binance.universe_size;
 cached[0]=0;
 for(int j=0;j<na;j++) { if(j) strcat(cached,","); strcat(cached,assets[j].sym); }
 snprintf(stamp,sizeof stamp,"%lld",(long long)time(NULL)); state_set("universe",cached); state_set("universe_at",stamp);
 return na;
}
static int update_market(const char *sym) {
 long long step=interval_ms(),now=(long long)time(NULL)*1000;
 if(!safe_symbol(sym) || !step) return 0;
 long long last=latest_bar(sym), cursor=last?last+step:(now/step-cfg.binance.history_bars)*step;
 while(cursor+step<=now) {
  int limit=(int)fmin(1500,(now-cursor)/step); char path[300];
  snprintf(path,sizeof path,"/fapi/v1/klines?symbol=%s&interval=%s&limit=%d&startTime=%lld",
           sym,cfg.binance.interval,limit,cursor);
  if(!request(path)) return 0;
  Bar batch[1500]; int count=0;
  for(int k=2;k<tok[1].next && count<1500;k=tok[k].next) {
   int v[11],j=k+1,c=0;
   while(j<tok[k].next && c<11) { v[c++]=j; j=tok[j].next; }
   if(c<11) continue;
   Bar b={.t=(long long)number(v[0]),.o=number(v[1]),.h=number(v[2]),.l=number(v[3]),.c=number(v[4]),
          .volume=number(v[5]),.v=number(v[7]),.trades=number(v[8]),.taker_base=number(v[9]),.b=number(v[10])};
   if(b.t<cursor || b.t+step>now || b.c<=0) continue;
   batch[count++]=b; cursor=b.t+step;
  }
  if(!count) break;
  if(!save_bars(sym,batch,count,step)) return 0;
 }
 return load_bars(sym)>0;
}
static double activity(void) {
 if(n<1 || !rows[n-1].valid) return -INFINITY;
 double *x=rows[n-1].x; return fabs(x[3])+2*x[6]+.002*fmax(x[7],0);
}
static int peg_like(void) {
 if(n<96) return 0;
 double prices[96],atrs[96];
 for(int j=0;j<96;j++) { int i=n-96+j; prices[j]=bars[i].c; atrs[j]=rows[i].valid?rows[i].x[6]:1; }
 for(int i=1;i<96;i++) for(int j=i;j>0 && prices[j]<prices[j-1];j--) {
  double t=prices[j]; prices[j]=prices[j-1]; prices[j-1]=t;
 }
 for(int i=1;i<96;i++) for(int j=i;j>0 && atrs[j]<atrs[j-1];j--) {
  double t=atrs[j]; atrs[j]=atrs[j-1]; atrs[j-1]=t;
 }
 double p=(prices[47]+prices[48])/2,a=(atrs[47]+atrs[48])/2;
 return p>=cfg.binance.peg_price_min && p<=cfg.binance.peg_price_max && a<=cfg.binance.peg_max_atr_pct;
}
