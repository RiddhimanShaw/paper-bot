static int demo_run(int replay) {
 config_defaults(); synthetic(); int i=ready();
 if(i<0 || !fit(n)) { fprintf(stderr,"Synthetic training failed.\n"); return 1; }
 Prediction p=predict("SYNTHETIC",i);
 printf("Synthetic model P(long) %.3f P(short) %.3f validation %.3f (%d)\n",p.up,p.down,p.precision,p.signals);
 if(replay) {
  int trades=0; double equity=cfg.execution.initial_capital; Position x={0}; int open=0;
  for(int j=1000;j<n;j++) {
   if((j-1000)%672==0 && !fit(j)) continue;
   if(open) { x.bars_open++; Exit out=evaluate_bar(x,bars[j],x.bars_open>=cfg.execution.max_position_bars);
    if(out.reason) { equity=fmax(0,equity+out.pnl); trades++; open=0; } }
   else { Prediction q=predict("SYNTHETIC",j); if(eligible(q)) { x=open_position(q,equity); if(!unsafe_position(x)) open=1; } }
  }
  printf("Synthetic walk-forward trades %d equity %.2f\n",trades,equity);
 } else puts(eligible(p)?"Eligible synthetic signal.":"No eligible synthetic signal.");
 return 0;
}
int main(int argc,char **argv) {
 const char *mode=argc>1?argv[1]:"demo",*config=NULL,*single=NULL;
 if(!strcmp(mode,"test")) return tests();
 if(!strcmp(mode,"demo") || !strcmp(mode,"demo-backtest")) return demo_run(!strcmp(mode,"demo-backtest"));
 if(strcmp(mode,"once") && strcmp(mode,"run") && strcmp(mode,"scan") && strcmp(mode,"backtest")) {
  fprintf(stderr,"Usage: %s [demo|demo-backtest|test|once|run|scan|backtest] [SYMBOL] [--config PATH]\n",argv[0]); return 2;
 }
 for(int i=2;i<argc;i++) {
  if(!strcmp(argv[i],"--config") && i+1<argc) config=argv[++i];
  else if(!single && safe_symbol(argv[i])) single=argv[i];
  else { fprintf(stderr,"Invalid argument: %s\n",argv[i]); return 2; }
 }
 if(!config) {
  if(!access("config.yml",R_OK)) config="config.yml";
  else if(!access("../config.yml",R_OK)) config="../config.yml";
  else if(!access("../config.example.yml",R_OK)) config="../config.example.yml";
  else config="config.example.yml";
 }
 if(!load_config(config) || !interval_ms()) return 1;
 char dir[STR]; snprintf(dir,sizeof dir,"%s",config); char *slash=strrchr(dir,'/');
 if(slash) { if(slash==dir) slash[1]=0; else *slash=0; if(chdir(dir)) { perror(dir); return 1; } }
 if(!storage_open()) return 1;
 int ok=1;
 if(!strcmp(mode,"backtest")) ok=backtest(single);
 else if(!strcmp(mode,"run")) {
  notify("Probability paper bot started. Paper positions only.");
  for(;;) { bot_cycle(single); sleep(cfg.execution.scan_seconds); }
 } else ok=bot_cycle(single);
 sqlite3_close(db); return ok?0:1;
}
