static void notify(const char *text) {
 puts(text); fflush(stdout);
 TelegramConfig *t=&cfg.telegram;
 if(!t->enabled) return;
 if(!*t->bot_token || !*t->chat_id) { fprintf(stderr,"Telegram credentials missing.\n"); return; }
 for(char *s=t->bot_token;*s;s++) if(!isalnum((unsigned char)*s) && !strchr(":_-",*s)) return;
 for(char *s=t->chat_id;*s;s++) if(!isdigit((unsigned char)*s) && *s!='-') return;
 FILE *f=popen("/usr/bin/curl -fsS --max-time 20 -K - >/dev/null 2>&1","w"); if(!f) return;
 fprintf(f,"url = \"https://api.telegram.org/bot%s/sendMessage\"\ndata-urlencode = \"chat_id=%s\"\n",t->bot_token,t->chat_id);
 fputs("data-urlencode = \"text=",f);
 for(const char *p=text;*p;p++) {
  if(*p=='\n') fputs("\\n",f);
  else { if(*p=='"' || *p=='\\') fputc('\\',f); fputc(*p,f); }
 }
 fputs("\"\n",f); if(pclose(f)) fprintf(stderr,"Telegram notification failed.\n");
}
static Position open_position(Prediction p,double equity) {
 ExecutionConfig *e=&cfg.execution; double dir=p.side?-1:1;
 Position x={0}; strcpy(x.symbol,p.symbol); x.side=p.side; x.entry=p.price*(1+dir*e->slippage_rate);
 x.notional=equity*e->notional_fraction; x.margin=x.notional/e->leverage; x.quantity=x.notional/x.entry;
 x.tp=x.entry*(1+dir*TP); x.sl=x.entry*(1-dir*SL);
 x.liq=x.entry*(1-dir*(1./e->leverage-e->maintenance_margin_rate));
 x.probability=p.probability; x.expected=p.expected; x.entry_fee=x.notional*e->taker_fee_rate;
 x.opened_at=x.last=p.time; return x;
}
static int unsafe_position(Position x) { return x.side?x.sl>=x.liq:x.sl<=x.liq; }
typedef struct { const char *reason; double price,pnl; } Exit;
static Exit evaluate_bar(Position x,Bar b,int force) {
 ExecutionConfig *e=&cfg.execution; int s=x.side;
 int liq=s?b.h>=x.liq:b.l<=x.liq, sl=s?b.h>=x.sl:b.l<=x.sl, tp=s?b.l<=x.tp:b.h>=x.tp;
 Exit out={0}; double rawexit;
 if(liq) { out.reason="LIQUIDATION"; rawexit=x.liq; }
 else if(sl && tp) { out.reason="SL_AMBIGUOUS"; rawexit=x.sl; }
 else if(sl) { out.reason="STOP_LOSS"; rawexit=x.sl; }
 else if(tp) { out.reason="TAKE_PROFIT"; rawexit=x.tp; }
 else if(force) { out.reason="TIME_EXIT"; rawexit=b.c; }
 else return out;
 double dir=s?-1:1; out.price=rawexit*(1-dir*e->slippage_rate);
 out.pnl=dir*(out.price-x.entry)*x.quantity-x.entry_fee-fabs(out.price*x.quantity)*e->taker_fee_rate-
         (liq?x.notional*e->liquidation_penalty_rate:0);
 return out;
}
static void position_save(const Position *x) {
 if(!x) { state_set("position","null"); return; }
 char q[1024]; snprintf(q,sizeof q,
 "{\"symbol\":\"%s\",\"side\":%d,\"entry\":%.17g,\"quantity\":%.17g,\"notional\":%.17g,\"margin\":%.17g,"
 "\"tp\":%.17g,\"sl\":%.17g,\"liq\":%.17g,\"probability\":%.17g,\"expected\":%.17g,\"entry_fee\":%.17g,"
 "\"opened_at\":%lld,\"last\":%lld,\"bars_open\":%d}",x->symbol,x->side,x->entry,x->quantity,x->notional,x->margin,
 x->tp,x->sl,x->liq,x->probability,x->expected,x->entry_fee,x->opened_at,x->last,x->bars_open);
 state_set("position",q);
}
static int position_load(Position *x) {
 char q[1024]; if(!state_get("position",q,sizeof q) || !strcmp(q,"null")) return 0;
 snprintf(json,sizeof json,"%s",q); p=nt=0; if(parse()!=1) return 0;
 memset(x,0,sizeof *x); jcopy(field(1,"symbol"),x->symbol,sizeof x->symbol);
 if(!safe_symbol(x->symbol)) return 0;
#define POSNUM(k) x->k=number(field(1,#k))
 POSNUM(side); POSNUM(entry); POSNUM(quantity); POSNUM(notional); POSNUM(margin); POSNUM(tp); POSNUM(sl);
 POSNUM(liq); POSNUM(probability); POSNUM(expected); POSNUM(entry_fee); POSNUM(opened_at); POSNUM(last); POSNUM(bars_open);
#undef POSNUM
 return 1;
}
static double equity_load(void) {
 char q[64]; return state_get("equity",q,sizeof q)?atof(q):cfg.execution.initial_capital;
}
static void equity_save(double equity) { char q[64]; snprintf(q,sizeof q,"%.17g",equity); state_set("equity",q); }
static void save_trade(Position x,Exit out,double equity) {
 sql("INSERT INTO trades(symbol,side,opened_at,entry,exit,probability,reason,pnl,equity_after,payload) "
     "VALUES(%Q,%Q,%lld,%!.17g,%!.17g,%!.17g,%Q,%!.17g,%!.17g,%Q)",
     x.symbol,x.side?"SHORT":"LONG",x.opened_at,x.entry,out.price,x.probability,out.reason,out.pnl,equity,"{}");
}
