static int monitor(Position x) {
 if(!update_market(x.symbol)) return 0;
 for(int i=0;i<n;i++) if(bars[i].t>x.last) {
  x.last=bars[i].t; x.bars_open++;
  Exit out=evaluate_bar(x,bars[i],x.bars_open>=cfg.execution.max_position_bars);
  if(out.reason) {
   double equity=fmax(0,equity_load()+out.pnl); save_trade(x,out,equity); equity_save(equity); position_save(NULL);
   char msg[256]; snprintf(msg,sizeof msg,"CLOSE %s %s\nReason %s\nP&L %.2f\nEquity %.2f",x.side?"SHORT":"LONG",x.symbol,out.reason,out.pnl,equity);
   notify(msg); return 1;
  }
 }
 position_save(&x); printf("Paper position remains open on %s.\n",x.symbol); return 1;
}
static int bot_cycle(const char *single) {
 Position pos; if(position_load(&pos)) return monitor(pos);
 if(single) {
  if(!safe_symbol(single)) return 0;
  na=1; memset(assets,0,sizeof assets); strcpy(assets[0].sym,single);
 } else if(!universe(0)) { fprintf(stderr,"No eligible contracts.\n"); return 0; }
 int total=na;
 work_symbols(assets,total,cfg.binance.download_workers,0);
 for(int j=0;j<total;j++) {
  assets[j].score=-INFINITY;
  if(!assets[j].ok || !load_bars(assets[j].sym)) continue;
  resolve_predictions(assets[j].sym); features();
  if(cfg.binance.exclude_peg_like && peg_like()) continue;
  assets[j].score=activity();
  printf("Scanned %d/%d %s\n",j+1,total,assets[j].sym); fflush(stdout);
 }
 qsort(assets,total,sizeof *assets,score_order);
 int selected=0; while(selected<total && selected<cfg.model.prefilter_size && isfinite(assets[selected].score)) selected++;
 work_symbols(assets,selected,cfg.model.model_workers,1);
 Prediction best={0}; int found=0,modeled=0;
 for(int j=0;j<total && modeled<cfg.model.prefilter_size && isfinite(assets[j].score);j++) {
  const char *sym=assets[j].sym;
  if(!assets[j].ok || !load_bars(sym)) continue;
  int i=ready(); if(i<0 || !prepare_model(sym)) continue;
  Prediction pred=predict(sym,i); save_prediction(pred); modeled++;
  printf("%s P(long) %.3f P(short) %.3f validation %.3f (%d) EV %.3f%%\n",
         sym,pred.up,pred.down,pred.precision,pred.signals,100*pred.expected);
  if(eligible(pred) && (!found || pred.expected>best.expected ||
     (pred.expected==best.expected && pred.probability>best.probability))) { best=pred; found=1; }
 }
 if(!found) { puts("No eligible paper signal."); return 1; }
 Position x=open_position(best,equity_load());
 if(unsafe_position(x)) { notify("SIGNAL REJECTED: stop lies beyond estimated liquidation."); return 1; }
 position_save(&x); char msg[512];
 snprintf(msg,sizeof msg,"OPEN %s %s (PAPER ONLY)\nProbability %.1f%%\nEntry %.8g\nTP %.8g\nSL %.8g\nMargin %.2f",
          x.side?"SHORT":"LONG",x.symbol,100*x.probability,x.entry,x.tp,x.sl,x.margin);
 notify(msg); return 1;
}
