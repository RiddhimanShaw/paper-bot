static sqlite3 *db;
static int sql(const char *fmt,...) {
 va_list ap; va_start(ap,fmt); char *q=sqlite3_vmprintf(fmt,ap); va_end(ap);
 if(!q) return 0;
 char *err=NULL; int rc=sqlite3_exec(db,q,NULL,NULL,&err);
 if(rc!=SQLITE_OK) { fprintf(stderr,"SQLite: %s\n",err?err:"error"); sqlite3_free(err); }
 sqlite3_free(q); return rc==SQLITE_OK;
}
static int storage_open(void) {
 if(sqlite3_open(cfg.storage.database,&db)!=SQLITE_OK) { fprintf(stderr,"Cannot open database\n"); return 0; }
 sqlite3_busy_timeout(db,5000);
 return sql("CREATE TABLE IF NOT EXISTS state(key TEXT PRIMARY KEY,value TEXT NOT NULL);"
 "CREATE TABLE IF NOT EXISTS trades(id INTEGER PRIMARY KEY AUTOINCREMENT,symbol TEXT,side TEXT,opened_at TEXT,"
 "closed_at TEXT DEFAULT CURRENT_TIMESTAMP,entry REAL,exit REAL,probability REAL,reason TEXT,pnl REAL,equity_after REAL,payload TEXT);"
 "CREATE TABLE IF NOT EXISTS candles(symbol TEXT NOT NULL,interval TEXT NOT NULL,open_time INTEGER NOT NULL,"
 "open REAL,high REAL,low REAL,close REAL,volume REAL,close_time INTEGER,quote_volume REAL,trades REAL,"
 "taker_base REAL,taker_quote REAL,PRIMARY KEY(symbol,interval,open_time));"
 "CREATE INDEX IF NOT EXISTS idx_candles_lookup ON candles(symbol,interval,open_time DESC);"
 "CREATE TABLE IF NOT EXISTS predictions(id INTEGER PRIMARY KEY AUTOINCREMENT,symbol TEXT NOT NULL,signal_time INTEGER NOT NULL,"
 "model_version TEXT NOT NULL,side TEXT NOT NULL,raw_p_up REAL,raw_p_down REAL,p_up REAL,p_down REAL,probability REAL,"
 "price REAL,tp_pct REAL,sl_pct REAL,horizon_bars INTEGER,expected_return REAL,calibration_samples INTEGER,"
 "validation_precision REAL,validation_signals INTEGER,outcome INTEGER,resolved_at INTEGER,UNIQUE(symbol,signal_time,model_version));"
 "CREATE INDEX IF NOT EXISTS idx_predictions_unresolved ON predictions(outcome,signal_time);");
}
static int state_get(const char *key,char *out,size_t cap) {
 sqlite3_stmt *st=NULL; int found=0; if(cap) *out=0;
 if(sqlite3_prepare_v2(db,"SELECT value FROM state WHERE key=?",-1,&st,NULL)!=SQLITE_OK) return 0;
 sqlite3_bind_text(st,1,key,-1,SQLITE_TRANSIENT);
 if(sqlite3_step(st)==SQLITE_ROW) { snprintf(out,cap,"%s",sqlite3_column_text(st,0)); found=1; }
 sqlite3_finalize(st); return found;
}
static void state_set(const char *key,const char *value) {
 sql("INSERT INTO state(key,value) VALUES(%Q,%Q) ON CONFLICT(key) DO UPDATE SET value=excluded.value",key,value);
}
static long long latest_bar(const char *sym) {
 sqlite3_stmt *st=NULL; long long t=0;
 if(sqlite3_prepare_v2(db,"SELECT MAX(open_time) FROM candles WHERE symbol=? AND interval=?",-1,&st,NULL)==SQLITE_OK) {
  sqlite3_bind_text(st,1,sym,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,cfg.binance.interval,-1,SQLITE_TRANSIENT);
  if(sqlite3_step(st)==SQLITE_ROW) t=sqlite3_column_int64(st,0);
 } sqlite3_finalize(st); return t;
}
static int save_bars(const char *sym,const Bar *data,int count,long long step) {
 sqlite3_stmt *st=NULL; int ok=1;
 if(!sql("BEGIN")) return 0;
 if(sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO candles VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)",-1,&st,NULL)!=SQLITE_OK) ok=0;
 for(int i=0;ok && i<count;i++) {
  Bar b=data[i]; sqlite3_bind_text(st,1,sym,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,cfg.binance.interval,-1,SQLITE_TRANSIENT);
  sqlite3_bind_int64(st,3,b.t); sqlite3_bind_double(st,4,b.o); sqlite3_bind_double(st,5,b.h); sqlite3_bind_double(st,6,b.l);
  sqlite3_bind_double(st,7,b.c); sqlite3_bind_double(st,8,b.volume); sqlite3_bind_int64(st,9,b.t+step-1);
  sqlite3_bind_double(st,10,b.v); sqlite3_bind_double(st,11,b.trades); sqlite3_bind_double(st,12,b.taker_base); sqlite3_bind_double(st,13,b.b);
  ok=sqlite3_step(st)==SQLITE_DONE; sqlite3_reset(st); sqlite3_clear_bindings(st);
 }
 sqlite3_finalize(st);
 if(!ok) { sql("ROLLBACK"); return 0; }
 sql("DELETE FROM candles WHERE symbol=%Q AND interval=%Q AND open_time NOT IN "
     "(SELECT open_time FROM candles WHERE symbol=%Q AND interval=%Q ORDER BY open_time DESC LIMIT %d)",
     sym,cfg.binance.interval,sym,cfg.binance.interval,cfg.binance.history_bars);
 return sql("COMMIT");
}
static int load_bars(const char *sym) {
 sqlite3_stmt *st=NULL; n=0;
 const char *q="SELECT * FROM (SELECT open_time,open,high,low,close,quote_volume,taker_quote,volume,trades,taker_base "
 "FROM candles WHERE symbol=? AND interval=? ORDER BY open_time DESC LIMIT ?) ORDER BY open_time";
 if(sqlite3_prepare_v2(db,q,-1,&st,NULL)!=SQLITE_OK) return 0;
 sqlite3_bind_text(st,1,sym,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,cfg.binance.interval,-1,SQLITE_TRANSIENT);
 sqlite3_bind_int(st,3,cfg.binance.history_bars);
 while(n<N && sqlite3_step(st)==SQLITE_ROW) {
  Bar *b=&bars[n++]; b->t=sqlite3_column_int64(st,0); b->o=sqlite3_column_double(st,1); b->h=sqlite3_column_double(st,2);
  b->l=sqlite3_column_double(st,3); b->c=sqlite3_column_double(st,4); b->v=sqlite3_column_double(st,5);
  b->b=sqlite3_column_double(st,6); b->volume=sqlite3_column_double(st,7); b->trades=sqlite3_column_double(st,8);
  b->taker_base=sqlite3_column_double(st,9);
 }
 sqlite3_finalize(st); return n;
}
static void save_prediction(Prediction p) {
 sql("INSERT OR IGNORE INTO predictions(symbol,signal_time,model_version,side,raw_p_up,raw_p_down,p_up,p_down,probability,"
 "price,tp_pct,sl_pct,horizon_bars,expected_return,calibration_samples,validation_precision,validation_signals) "
 "VALUES(%Q,%lld,'c-v3',%Q,%!.17g,%!.17g,%!.17g,%!.17g,%!.17g,%!.17g,%!.17g,%!.17g,%d,%!.17g,%d,%!.17g,%d)",
 p.symbol,p.time,p.side?"SHORT":"LONG",p.raw_up,p.raw_down,p.up,p.down,p.probability,p.price,TP,SL,H,p.expected,p.cal,p.precision,p.signals);
}
static void resolve_predictions(const char *sym) {
 sqlite3_stmt *st=NULL;
 if(sqlite3_prepare_v2(db,"SELECT id,signal_time,side,price,tp_pct,sl_pct,horizon_bars FROM predictions "
 "WHERE symbol=? AND outcome IS NULL ORDER BY signal_time LIMIT 5000",-1,&st,NULL)!=SQLITE_OK) return;
 sqlite3_bind_text(st,1,sym,-1,SQLITE_TRANSIENT);
 while(sqlite3_step(st)==SQLITE_ROW) {
  long long id=sqlite3_column_int64(st,0), t=sqlite3_column_int64(st,1);
  int side=!strcmp((const char*)sqlite3_column_text(st,2),"SHORT"), horizon=sqlite3_column_int(st,6);
  double price=sqlite3_column_double(st,3),tp=sqlite3_column_double(st,4),sl=sqlite3_column_double(st,5);
  int k=0; while(k<n && bars[k].t<=t) k++;
  if(k==0 || bars[k-1].t!=t || k+horizon>n || horizon<1) continue;
  int success=0;
  for(int j=k;j<k+horizon;j++) {
   int hit=side?bars[j].l<=price*(1-tp):bars[j].h>=price*(1+tp);
   int stop=side?bars[j].h>=price*(1+sl):bars[j].l<=price*(1-sl);
   if(hit||stop) { success=hit&&!stop; break; }
  }
  sql("UPDATE predictions SET outcome=%d,resolved_at=%lld WHERE id=%lld",success,bars[k+horizon-1].t,id);
 }
 sqlite3_finalize(st);
}
