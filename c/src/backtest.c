typedef struct { int count; double sum; } GroupStat;
typedef struct {
 char sym[32]; Bar *bar; Row *row; int count,active; double score; Model *model;
} Frame;
static Frame frames[MAXSYM];
static int frame_index(Frame *f,long long t) {
 int lo=0,hi=f->count;
 while(lo<hi) { int mid=lo+(hi-lo)/2; if(f->bar[mid].t<t) lo=mid+1; else hi=mid; }
 return lo<f->count && f->bar[lo].t==t?lo:-1;
}
static int lower_bar(Frame *f,long long t) {
 int lo=0,hi=f->count;
 while(lo<hi) { int mid=lo+(hi-lo)/2; if(f->bar[mid].t<t) lo=mid+1; else hi=mid; }
 return lo;
}
static int frame_score_order(const void *a,const void *b) {
 Frame *const *x=a,*const *y=b; return (*x)->score>(*y)->score?-1:(*x)->score<(*y)->score;
}
static void utc_stamp(char *out,size_t size) {
 time_t now=time(NULL); struct tm t; gmtime_r(&now,&t); strftime(out,size,"%Y%m%d_%H%M%S",&t);
}
static int backtest(const char *single) {
 if(single) { if(!safe_symbol(single)) return 0; na=1; strcpy(assets[0].sym,single); }
 else if(!universe(0)) return 0;
 work_symbols(assets,na,cfg.binance.download_workers,0);
 int success=0, count=0; long long first=INT64_MAX,last=0,step=interval_ms();
 if(!step) return 0;
 memset(frames,0,sizeof frames);
 for(int j=0;j<na;j++) {
  if(!assets[j].ok || !load_bars(assets[j].sym)) continue;
  features(); Frame *f=&frames[count];
  f->bar=malloc(n*sizeof(Bar)); f->row=malloc(n*sizeof(Row)); f->model=malloc(sizeof models);
  if(!f->bar || !f->row || !f->model) { free(f->bar); free(f->row); free(f->model); memset(f,0,sizeof *f); break; }
  strcpy(f->sym,assets[j].sym); f->count=n; memcpy(f->bar,bars,n*sizeof(Bar)); memcpy(f->row,rows,n*sizeof(Row));
  if(bars[0].t<first) first=bars[0].t;
  if(bars[n-1].t>last) last=bars[n-1].t;
  count++;
 }
 if(!count) { fprintf(stderr,"No backtest data.\n"); return 0; }
 mkdir(cfg.storage.report_directory,0700); char stamp[32],path[STR*2]; utc_stamp(stamp,sizeof stamp);
 snprintf(path,sizeof path,"%s/backtest_trades_%s.csv",cfg.storage.report_directory,stamp); FILE *tr=fopen(path,"w");
 snprintf(path,sizeof path,"%s/backtest_equity_%s.csv",cfg.storage.report_directory,stamp); FILE *eqf=fopen(path,"w");
 if(!tr || !eqf) { if(tr) fclose(tr); if(eqf) fclose(eqf); goto cleanup; }
 fprintf(tr,"time,symbol,side,entry,exit,reason,pnl,equity\n"); fprintf(eqf,"time,equity\n");
 double equity=cfg.execution.initial_capital,peak=equity,draw=0,win_sum=0,loss_sum=0;
 GroupStat byside[2]={{0}}, bysymbol[MAXSYM]={{0}};
 int trades=0,wins=0,streak=0,longest=0,eval=0,passp=0,passe=0,passc=0,passv=0,passprec=0,all=0;
 double maxp=0,maxraw=0,maxprec=0; int maxsig=0;
 Position pos={0}; int open=0; long long next=first+(long long)cfg.model.backtest_training_days*86400000;
 long long retrain=next, window=(long long)cfg.model.backtest_training_days*86400000;
 if(next>last) { fprintf(stderr,"History shorter than backtest_training_days.\n"); fclose(tr); fclose(eqf); goto cleanup; }
 for(long long t=next;t<=last;t+=step) {
  if(t>=retrain) {
   Frame *rank[MAXSYM]; int nr=0;
   for(int j=0;j<count;j++) {
    Frame *f=&frames[j]; f->active=0; int end=lower_bar(f,t),start=lower_bar(f,t-window);
    if(end-start<cfg.model.min_training_rows) continue;
    Row r=f->row[end-1]; if(!r.valid) continue;
    f->score=fabs(r.x[3])+2*r.x[6]+.002*fmax(r.x[7],0); rank[nr++]=f;
   }
   qsort(rank,nr,sizeof *rank,frame_score_order);
   for(int j=0;j<nr && j<cfg.model.backtest_universe_size;j++) {
    Frame *f=rank[j]; int end=lower_bar(f,t),start=lower_bar(f,t-window);
    n=end-start; memcpy(bars,f->bar+start,n*sizeof(Bar)); features();
    if(fit(n)) { memcpy(f->model,models,sizeof models); f->active=1; }
   }
   printf("Backtest retrained at %lld.\n",t);
   retrain=t+(long long)cfg.model.backtest_retrain_days*86400000;
  }
  if(open) {
   for(int j=0;j<count;j++) if(!strcmp(frames[j].sym,pos.symbol)) {
    int i=frame_index(&frames[j],t);
    if(i>=0) {
     pos.bars_open++; Exit out=evaluate_bar(pos,frames[j].bar[i],pos.bars_open>=cfg.execution.max_position_bars);
     if(out.reason) {
      equity=fmax(0,equity+out.pnl); trades++; wins+=out.pnl>0;
      byside[pos.side].count++; byside[pos.side].sum+=out.pnl; bysymbol[j].count++; bysymbol[j].sum+=out.pnl;
      if(out.pnl>0) { win_sum+=out.pnl; streak=0; } else { loss_sum+=out.pnl; if(++streak>longest) longest=streak; }
      fprintf(tr,"%lld,%s,%s,%.10g,%.10g,%s,%.8g,%.8g\n",t,pos.symbol,pos.side?"SHORT":"LONG",pos.entry,out.price,out.reason,out.pnl,equity);
      open=0;
     }
    }
    break;
   }
  } else {
   Prediction best={0}; int found=0;
   for(int j=0;j<count;j++) {
    Frame *f=&frames[j]; if(!f->active) continue;
    int i=frame_index(f,t); if(i<0 || !f->row[i].valid) continue;
    rows[0]=f->row[i]; bars[0]=f->bar[i]; memcpy(models,f->model,sizeof models);
    Prediction pred=predict(f->sym,0); eval++;
    int gp=pred.probability>=cfg.model.min_entry_probability,ge=pred.expected>=cfg.execution.min_expected_return_on_equity;
    int gc=pred.cal>=cfg.model.min_calibration_samples,gv=pred.signals>=cfg.model.min_validation_trades;
    int gpr=pred.precision>=cfg.model.min_validation_precision;
    passp+=gp; passe+=ge; passc+=gc; passv+=gv; passprec+=gpr;
    maxp=fmax(maxp,pred.probability); maxraw=fmax(maxraw,fmax(pred.raw_up,pred.raw_down));
    maxprec=fmax(maxprec,pred.precision); if(pred.signals>maxsig) maxsig=pred.signals;
    if(gp && ge && gc && gv && gpr) {
     all++;
     if(!found || pred.expected>best.expected || (pred.expected==best.expected && pred.probability>best.probability)) { best=pred; found=1; }
    }
   }
   if(found) { pos=open_position(best,equity); open=1; }
  }
  peak=fmax(peak,equity); if(peak>0) draw=fmax(draw,(peak-equity)/peak);
  fprintf(eqf,"%lld,%.8g\n",t,equity);
 }
 fclose(tr); fclose(eqf);
 snprintf(path,sizeof path,"%s/backtest_summary_%s.json",cfg.storage.report_directory,stamp); FILE *sum=fopen(path,"w");
 if(sum) {
  fprintf(sum,"{\n  \"trades\": %d, \"initial_equity\": %.8g, \"final_equity\": %.8g, \"net_pnl\": %.8g,\n"
   "  \"win_rate\": %.8g, \"profit_factor\": ",trades,cfg.execution.initial_capital,equity,equity-cfg.execution.initial_capital,trades?(double)wins/trades:0);
  if(loss_sum<0) fprintf(sum,"%.8g",win_sum/-loss_sum); else fputs("null",sum);
  fprintf(sum,", \"average_pnl\": ");
  if(trades) fprintf(sum,"%.8g",(win_sum+loss_sum)/trades); else fputs("null",sum);
  fputs(", \"average_win\": ",sum); if(wins) fprintf(sum,"%.8g",win_sum/wins); else fputs("null",sum);
  fputs(", \"average_loss\": ",sum); if(trades>wins) fprintf(sum,"%.8g",loss_sum/(trades-wins)); else fputs("null",sum);
  fputs(", \"by_side\": {",sum);
  for(int j=0;j<2;j++) {
   if(j) fputc(',',sum);
   fprintf(sum,"\"%s\":{\"count\":%d,\"sum\":%.8g,\"mean\":%.8g}",j?"SHORT":"LONG",
    byside[j].count,byside[j].sum,byside[j].count?byside[j].sum/byside[j].count:0);
  }
  fputs("}, \"by_symbol\": {",sum); int groups=0;
  for(int j=0;j<count;j++) if(bysymbol[j].count) {
   if(groups++) fputc(',',sum);
   fprintf(sum,"\"%s\":{\"count\":%d,\"sum\":%.8g,\"mean\":%.8g}",frames[j].sym,bysymbol[j].count,
    bysymbol[j].sum,bysymbol[j].sum/bysymbol[j].count);
  }
  fputc('}',sum);
  fprintf(sum,", \"max_drawdown\": %.8g, \"longest_losing_streak\": %d, \"fees_are_included\": true,\n"
   "  \"signal_diagnostics\": {\"predictions_evaluated\": %d, \"pass_entry_probability\": %d, \"pass_expected_return\": %d,"
   " \"pass_calibration_samples\": %d, \"pass_validation_signals\": %d, \"pass_validation_precision\": %d, \"fully_eligible\": %d,"
   " \"max_calibrated_probability\": %.8g, \"max_raw_probability\": %.8g, \"max_validation_signals\": %d, \"max_validation_precision\": %.8g}\n}\n",
   -draw,longest,eval,passp,passe,passc,passv,passprec,all,maxp,maxraw,maxsig,maxprec);
  fclose(sum);
 }
 printf("Backtest trades %d, final equity %.2f, report %s\n",trades,equity,path);
 success=1;
cleanup:
 for(int j=0;j<count;j++) { free(frames[j].bar); free(frames[j].row); free(frames[j].model); }
 return success;
}
