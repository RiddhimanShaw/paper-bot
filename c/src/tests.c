static int barrier(int i,int horizon,double tp,double sl,int side) {
 for(int j=i+1;j<n && j<=i+horizon;j++) {
  int hit=side?bars[j].l<=bars[i].c*(1-tp):bars[j].h>=bars[i].c*(1+tp);
  int stop=side?bars[j].h>=bars[i].c*(1+sl):bars[j].l<=bars[i].c*(1-sl);
  if(hit || stop) return hit && !stop;
 }
 return 0;
}
static int triple_label(int i,int horizon,double tp,double sl) {
 for(int j=i+1;j<n && j<=i+horizon;j++) {
  int up=bars[j].h>=bars[i].c*(1+tp),down=bars[j].l<=bars[i].c*(1-sl);
  if(down) return -1;
  if(up) return 1;
 }
 return 0;
}
static void synthetic(void) {
 unsigned seed=7231; double c=100; n=2400;
 for(int i=0;i<n;i++) {
  double u[4]; for(int j=0;j<4;j++) { seed=1664525u*seed+1013904223u; u[j]=(seed>>8)/16777216.; }
  double o=c; c=o*exp(.0015*sin(i/26.)+.0008*sin(i/91.)+(u[0]+u[1]+u[2]-1.5)*.009);
  double v=100000*(.6+u[3]);
  bars[i]=(Bar){.t=1700000000000LL+i*900000LL,.o=o,.h=fmax(o,c)*(1+u[1]*.003),
   .l=fmin(o,c)*(1-u[2]*.003),.c=c,.v=v,.b=v*(.35+.3*u[3])};
 }
}
static int tests(void) {
 int fail=0;
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); fail++; } } while(0)
 config_defaults(); n=4;
 bars[0]=(Bar){.c=100}; bars[1]=(Bar){.h=102,.l=99.8,.c=100};
 bars[2]=(Bar){.h=100,.l=98,.c=100}; bars[3]=(Bar){.h=100,.l=100,.c=100};
 CHECK(triple_label(0,2,.01,.01)==1); CHECK(triple_label(1,2,.01,.01)==-1);
 bars[1]=(Bar){.h=100.3,.l=99.3,.c=100}; bars[2]=(Bar){.h=100.3,.l=98.9,.c=100};
 CHECK(barrier(0,2,.01,.004,0)==0); CHECK(barrier(0,2,.01,.004,1)==1);
 Prediction p={.symbol="BTCUSDT",.price=100,.probability=.7};
 cfg.execution.leverage=10; cfg.execution.slippage_rate=0; cfg.model.stop_loss_pct=.005;
 Position x=open_position(p,450); Exit out=evaluate_bar(x,(Bar){.h=101.1,.l=100,.c=101},0);
 CHECK(out.reason && !strcmp(out.reason,"TAKE_PROFIT")); CHECK(fabs(x.margin-45)<1e-8);
 CHECK(fabs(out.pnl-4.04775)<1e-6);
 cfg.execution.leverage=100; cfg.model.stop_loss_pct=.008; x=open_position(p,450);
 out=evaluate_bar(x,(Bar){.h=100,.l=99.3,.c=99.5},0); CHECK(out.reason && !strcmp(out.reason,"LIQUIDATION"));
 config_defaults(); n=120;
 for(int i=0;i<n;i++) { double c=1+((i%3)-1)*.0001; bars[i]=(Bar){.t=1700000000000LL+i*900000LL,
 .o=c,.h=c+.0002,.l=c-.0002,.c=c,.v=1,.b=.5}; }
 features(); CHECK(peg_like());
 strcpy(cfg.storage.database,":memory:"); CHECK(storage_open());
 p=(Prediction){.symbol="BTCUSDT",.time=123,.price=100,.probability=.7,.cal=300,.signals=120};
 save_prediction(p); save_prediction(p);
 sqlite3_stmt *st=NULL;
 CHECK(sqlite3_prepare_v2(db,"SELECT COUNT(*) FROM predictions",-1,&st,NULL)==SQLITE_OK);
 CHECK(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==1); sqlite3_finalize(st);
 n=13;
 for(int i=0;i<n;i++) bars[i]=(Bar){.t=123+i*900000LL,.o=100,.h=100,.l=100,.c=100,.v=10,.b=5};
 bars[1].h=102;
 resolve_predictions("BTCUSDT");
 CHECK(sqlite3_prepare_v2(db,"SELECT outcome FROM predictions",-1,&st,NULL)==SQLITE_OK);
 CHECK(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==1); sqlite3_finalize(st);
 CHECK(save_bars("BTCUSDT",bars,n,900000));
 CHECK(load_bars("BTCUSDT")==13 && bars[1].h==102);
 Position saved=open_position(p,450),restored;
 position_save(&saved); CHECK(position_load(&restored) && fabs(restored.entry-saved.entry)<1e-8);
 position_save(NULL); CHECK(!position_load(&restored));
 CHECK(sqlite3_close(db)==SQLITE_OK); db=NULL;
 printf("C tests: %s (%d failures)\n",fail?"FAILED":"passed",fail); return fail?1:0;
#undef CHECK
}
