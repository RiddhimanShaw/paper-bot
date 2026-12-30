static void config_defaults(void) {
 memset(&cfg,0,sizeof cfg);
 BinanceConfig *b=&cfg.binance;
 strcpy(b->base_url,"https://fapi.binance.com"); strcpy(b->interval,"15m"); strcpy(b->quote_asset,"USDT");
 b->history_bars=17280; b->universe_size=100; b->download_workers=10; b->incremental_bars=5;
 b->universe_refresh_minutes=60; b->exclude_peg_like=1; b->peg_price_min=.95; b->peg_price_max=1.05; b->peg_max_atr_pct=.003;
 ModelConfig *m=&cfg.model;
 m->horizon_bars=12; m->take_profit_pct=.01; m->stop_loss_pct=.004; m->min_entry_probability=.70;
 m->validation_signal_threshold=.55; m->min_training_rows=400; m->calibration_fraction=.2; m->test_fraction=.2;
 m->min_calibration_samples=200; m->min_validation_trades=100; m->min_validation_precision=.52;
 m->random_state=42; m->retrain_minutes=360; m->prefilter_size=25; m->model_workers=4;
 m->backtest_training_days=90; m->backtest_retrain_days=7; m->backtest_universe_size=25;
 ExecutionConfig *e=&cfg.execution;
 e->initial_capital=450; e->leverage=100; e->notional_fraction=1; e->taker_fee_rate=.0005; e->slippage_rate=.0002;
 e->maintenance_margin_rate=.004; e->funding_rate_per_8h=.0001; e->scan_seconds=60; e->max_position_bars=12;
 e->min_expected_return_on_equity=.0001; e->liquidation_penalty_rate=.002;
 strcpy(cfg.storage.database,"paperbot.sqlite3"); strcpy(cfg.storage.model_directory,"models"); strcpy(cfg.storage.report_directory,"reports");
}
static yaml_node_t *ymap(yaml_document_t *doc,yaml_node_t *map,const char *key) {
 if(!map || map->type!=YAML_MAPPING_NODE) return NULL;
 for(yaml_node_pair_t *p=map->data.mapping.pairs.start;p<map->data.mapping.pairs.top;p++) {
  yaml_node_t *k=yaml_document_get_node(doc,p->key);
  if(k && k->type==YAML_SCALAR_NODE && !strcmp((char*)k->data.scalar.value,key)) return yaml_document_get_node(doc,p->value);
 }
 return NULL;
}
static const char *yscalar(yaml_node_t *n) { return n && n->type==YAML_SCALAR_NODE?(char*)n->data.scalar.value:NULL; }
static int load_config(const char *path) {
 config_defaults(); FILE *f=fopen(path,"rb"); if(!f) { perror(path); return 0; }
 yaml_parser_t parser; yaml_document_t doc;
 if(!yaml_parser_initialize(&parser)) { fclose(f); return 0; }
 yaml_parser_set_input_file(&parser,f);
 if(!yaml_parser_load(&parser,&doc)) { fprintf(stderr,"Invalid YAML: %s\n",parser.problem?parser.problem:"parse error"); yaml_parser_delete(&parser); fclose(f); return 0; }
 yaml_node_t *root=yaml_document_get_root_node(&doc), *section; const char *v;
#define YVAL(k) (v=yscalar(ymap(&doc,section,#k)))
#define YINT(obj,k) do { if(YVAL(k)) (obj).k=atoi(v); } while(0)
#define YDBL(obj,k) do { if(YVAL(k)) (obj).k=atof(v); } while(0)
#define YSTR(obj,k) do { if(YVAL(k)) snprintf((obj).k,sizeof (obj).k,"%s",v); } while(0)
 section=ymap(&doc,root,"binance");
 BinanceConfig b=cfg.binance;
 YSTR(b,base_url); YSTR(b,interval); YSTR(b,quote_asset); YINT(b,history_bars); YINT(b,universe_size);
 YINT(b,download_workers); YINT(b,incremental_bars); YINT(b,universe_refresh_minutes);
 if(YVAL(exclude_peg_like)) b.exclude_peg_like=!strcmp(v,"true") || !strcmp(v,"True") || !strcmp(v,"1");
 YDBL(b,peg_price_min); YDBL(b,peg_price_max); YDBL(b,peg_max_atr_pct);
 const char *lists[]={"symbol_allowlist","symbol_denylist"};
 for(int j=0;j<2;j++) {
  yaml_node_t *seq=ymap(&doc,section,lists[j]);
  if(seq && seq->type==YAML_SEQUENCE_NODE) for(yaml_node_item_t *i=seq->data.sequence.items.start;i<seq->data.sequence.items.top;i++) {
   const char *s=yscalar(yaml_document_get_node(&doc,*i)); int *count=j?&b.nd:&b.na;
   if(s && *count<MAXSYM) { snprintf(j?b.deny[*count]:b.allow[*count],32,"%s",s); (*count)++; }
  }
 }
 cfg.binance=b; section=ymap(&doc,root,"model"); ModelConfig m=cfg.model;
 YINT(m,horizon_bars); YDBL(m,take_profit_pct); YDBL(m,stop_loss_pct); YDBL(m,min_entry_probability);
 YDBL(m,validation_signal_threshold); YINT(m,min_training_rows); YDBL(m,calibration_fraction); YDBL(m,test_fraction);
 YINT(m,min_calibration_samples); YINT(m,min_validation_trades); YDBL(m,min_validation_precision);
 YINT(m,random_state); YINT(m,retrain_minutes); YINT(m,prefilter_size); YINT(m,model_workers);
 YINT(m,backtest_training_days); YINT(m,backtest_retrain_days); YINT(m,backtest_universe_size); cfg.model=m;
 section=ymap(&doc,root,"execution"); ExecutionConfig e=cfg.execution;
 YDBL(e,initial_capital); YINT(e,leverage); YDBL(e,notional_fraction); YDBL(e,taker_fee_rate);
 YDBL(e,slippage_rate); YDBL(e,maintenance_margin_rate); YDBL(e,funding_rate_per_8h);
 YINT(e,scan_seconds); YINT(e,max_position_bars); YDBL(e,min_expected_return_on_equity);
 YDBL(e,liquidation_penalty_rate); cfg.execution=e;
 section=ymap(&doc,root,"telegram"); TelegramConfig t=cfg.telegram;
 if(YVAL(enabled)) t.enabled=!strcmp(v,"true") || !strcmp(v,"True") || !strcmp(v,"1");
 YSTR(t,bot_token); YSTR(t,chat_id);
 if(getenv("TELEGRAM_BOT_TOKEN")) snprintf(t.bot_token,sizeof t.bot_token,"%s",getenv("TELEGRAM_BOT_TOKEN"));
 if(getenv("TELEGRAM_CHAT_ID")) snprintf(t.chat_id,sizeof t.chat_id,"%s",getenv("TELEGRAM_CHAT_ID"));
 if(getenv("TELEGRAM_ENABLED")) t.enabled=!strcmp(getenv("TELEGRAM_ENABLED"),"1");
 cfg.telegram=t; section=ymap(&doc,root,"storage"); StorageConfig s=cfg.storage;
 YSTR(s,database); YSTR(s,model_directory); YSTR(s,report_directory); cfg.storage=s;
 yaml_document_delete(&doc); yaml_parser_delete(&parser); fclose(f);
 if(e.notional_fraction<=0 || e.notional_fraction>1 || e.leverage<1 || m.take_profit_pct<=0 || m.stop_loss_pct<=0 ||
    m.horizon_bars<1 || m.horizon_bars>=N/4 || m.calibration_fraction<=0 || m.test_fraction<=0 ||
    m.calibration_fraction+m.test_fraction>=.5 || b.history_bars<100 || b.history_bars>N ||
    b.universe_size<1 || b.universe_size>MAXSYM || m.backtest_retrain_days<1 || e.max_position_bars<1 || e.scan_seconds<1) {
  fprintf(stderr,"Invalid configuration values.\n"); return 0;
 }
 return 1;
#undef YVAL
#undef YINT
#undef YDBL
#undef YSTR
}
