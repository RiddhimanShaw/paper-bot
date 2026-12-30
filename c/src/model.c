#define H (cfg.model.horizon_bars)
#define TP (cfg.model.take_profit_pct)
#define SL (cfg.model.stop_loss_pct)
static Bar bars[N]; static Row rows[N]; static Model models[2]; static int n;
static double logits[N], grad[N], hes[N], ema1,ema2,gain,loss,atr;
static int ids[N], scratch[N];
static double sig(double x) { return 1/(1+exp(-fmax(-35,fmin(35,x)))); }
static double meanlog(int i) { return log1p(bars[i].v); }

static void features(void) {
    memset(rows,0,sizeof rows);
    for(int i=0;i<n;i++) {
        Bar b=bars[i]; double d=i?b.c-bars[i-1].c:0;
        if(!i) { ema1=ema2=b.c; gain=loss=0; atr=b.h-b.l; }
        else {
            ema1+=2./21*(b.c-ema1); ema2+=2./101*(b.c-ema2);
            gain+=(fmax(d,0)-gain)/14; loss+=(fmax(-d,0)-loss)/14;
            atr+=(fmax(b.h-b.l,fmax(fabs(b.h-bars[i-1].c),fabs(b.l-bars[i-1].c)))-atr)/14;
        }
        if(i<49 || b.c<=0 || b.o<=0 || b.v<=0 || loss<=0) continue;
        Row *r=&rows[i]; double *x=r->x, m=0,s=0;
        int lag[]={1,3,6,12};
        for(int j=0;j<4;j++) x[j]=b.c/bars[i-lag[j]].c-1;
        x[4]=ema1/ema2-1; x[5]=100-100/(1+gain/loss); x[6]=atr/b.c;
        for(int j=i-49;j<=i;j++) { double z=meanlog(j); m+=z/50; s+=z*z/50; }
        x[7]=(meanlog(i)-m)/sqrt(fmax(1e-12,(s-m*m)*50/49));
        x[8]=(b.h-b.l)/b.c; x[9]=(b.c-b.o)/b.o; x[10]=b.b/b.v;
        double angle=2*3.141592653589793*(double)(b.t%86400000)/86400000;
        x[11]=sin(angle); x[12]=cos(angle); r->valid=1;
        for(int j=0;j<F;j++) if(!isfinite(x[j])) r->valid=0;
        for(int side=0;side<2;side++) {
            r->y[side]=0;
            for(int j=i+1;j<=i+H && j<n;j++) {
                int tp=side?bars[j].l<=b.c*(1-TP):bars[j].h>=b.c*(1+TP);
                int sl=side?bars[j].h>=b.c*(1+SL):bars[j].l<=b.c*(1-SL);
                if(tp||sl) { r->y[side]=tp&&!sl; break; }
            }
        }
    }
}
/* Newton gradient boosting, shallow trees with bounded split candidates. */
static void grow(Node *tree,int at,int depth,int *ix,int count) {
    double g=0,h=0,best=0,cut=0; int feat=-1;
    for(int k=0;k<count;k++) { g+=grad[ix[k]]; h+=hes[ix[k]]; }
    tree[at]=(Node){-1,0,fmax(-2,fmin(2,g/(h+1)))};
    if(depth==DEPTH || count<32) return;
    for(int f=0;f<F;f++) {
        double lo=INFINITY,hi=-INFINITY;
        for(int k=0;k<count;k++) { double v=rows[ix[k]].x[f]; lo=fmin(lo,v); hi=fmax(hi,v); }
        if(hi-lo<1e-10) continue;
        double gs[12]={0},hs[12]={0}; int ns[12]={0};
        for(int k=0;k<count;k++) {
            int i=ix[k], bin=(int)(12*(rows[i].x[f]-lo)/(hi-lo));
            if(bin>11) bin=11;
            gs[bin]+=grad[i]; hs[bin]+=hes[i]; ns[bin]++;
        }
        double gl=0,hl=0; int nl=0;
        for(int b=0;b<11;b++) {
            gl+=gs[b]; hl+=hs[b]; nl+=ns[b];
            if(nl<16 || count-nl<16) continue;
            double score=gl*gl/(hl+1)+(g-gl)*(g-gl)/(h-hl+1)-g*g/(h+1);
            if(score>best) { best=score; feat=f; cut=lo+(hi-lo)*(b+1)/12; }
        }
    }
    if(feat<0) return;
    int l=0,r=0;
    for(int k=0;k<count;k++) if(rows[ix[k]].x[feat]<cut) scratch[l++]=ix[k];
    r=l;
    for(int k=0;k<count;k++) if(rows[ix[k]].x[feat]>=cut) scratch[r++]=ix[k];
    memcpy(ix,scratch,count*sizeof *ix);
    tree[at]=(Node){feat,cut,0};
    grow(tree,2*at+1,depth+1,ix,l);
    grow(tree,2*at+2,depth+1,ix+l,count-l);
}
static double leaf(Node *t,int i) {
    int k=0;
    while(t[k].f>=0) k=2*k+1+(rows[i].x[t[k].f]>=t[k].cut);
    return t[k].val;
}
static double raw(Model *m,int i) {
    double z=m->base;
    for(int r=0;r<R;r++) z+=.05*leaf(m->tree[r],i);
    return sig(z);
}
static int train(Model *m,int side,int end) {
    memset(m,0,sizeof *m);
    int a=49+(int)((end-49)*(1-cfg.model.calibration_fraction-cfg.model.test_fraction))-H;
    int b=49+(int)((end-49)*(1-cfg.model.test_fraction))-H;
    int count=0, positives=0;
    for(int i=49;i<a;i++) if(rows[i].valid) { ids[count++]=i; positives+=rows[i].y[side]; }
    if(end-49-H<cfg.model.min_training_rows || count<20 || !positives || positives==count) return 0;
    m->base=log((double)positives/(count-positives));
    for(int k=0;k<count;k++) logits[ids[k]]=m->base;
    for(int t=0;t<R;t++) {
        for(int k=0;k<count;k++) {
            int i=ids[k]; double p=sig(logits[i]);
            grad[i]=rows[i].y[side]-p; hes[i]=p*(1-p);
        }
        grow(m->tree[t],0,0,ids,count);
        for(int k=0;k<count;k++) logits[ids[k]]+=.05*leaf(m->tree[t],ids[k]);
    }
    /* Platt calibration on the next chronological segment. */
    int pos=0; m->a=1; m->b=0;
    for(int i=a+H;i<b;i++) if(rows[i].valid) { m->cal++; pos+=rows[i].y[side]; }
    if(m->cal<20 || !pos || pos==m->cal) return 0;
    for(int iter=0;iter<25;iter++) {
        double ga=-m->a,gb=0,aa=1,ab=0,bb=1e-6;
        for(int i=a+H;i<b;i++) if(rows[i].valid) {
            double x=raw(m,i),p=sig(m->a*x+m->b),w=p*(1-p),e=rows[i].y[side]-p;
            ga+=e*x; gb+=e; aa+=w*x*x; ab+=w*x; bb+=w;
        }
        double det=aa*bb-ab*ab;
        if(det<1e-12) break;
        double da=(bb*ga-ab*gb)/det, db=(aa*gb-ab*ga)/det;
        double scale=fmax(1,fmax(fabs(da),fabs(db))/2);
        m->a+=da/scale; m->b+=db/scale;
        if(fabs(da)+fabs(db)<1e-6) break;
    }
    return 1;
}
static double prob(Model *m,int i) { return sig(m->a*raw(m,i)+m->b); }
static int fit(int end) {
    if(!train(&models[0],0,end) || !train(&models[1],1,end)) return 0;
    int start=49+(int)((end-49)*(1-cfg.model.test_fraction)), count=0, good=0;
    for(int i=start;i<end-H;i++) if(rows[i].valid) {
        double u=prob(&models[0],i),d=prob(&models[1],i);
        if(fmax(u,d)>=cfg.model.validation_signal_threshold) { count++; good+=rows[i].y[d>u]; }
    }
    for(int s=0;s<2;s++) { models[s].signals=count; models[s].precision=count?(double)good/count:0; }
    return 1;
}


static int ready(void) { features(); for(int i=n-1;i>=0;i--) if(rows[i].valid) return i; return -1; }
static int model_path(char *out,size_t size,const char *symbol) {
 return snprintf(out,size,"%s/%s_h%d_tp%.9g_sl%.9g.cmodel",cfg.storage.model_directory,symbol,H,TP,SL)<(int)size;
}
static int model_load(const char *symbol) {
 char path[STR*2]; if(!model_path(path,sizeof path,symbol)) return 0;
 FILE *f=fopen(path,"rb"); long long stamp=0; int ok=0;
 if(f) { if(fread(&stamp,sizeof stamp,1,f)==1 && fread(models,sizeof models,1,f)==1 &&
     time(NULL)>=stamp && time(NULL)-stamp<cfg.model.retrain_minutes*60LL) ok=1;
  fclose(f);
 }
 return ok;
}
static void model_save(const char *symbol) {
 char path[STR*2]; if(!model_path(path,sizeof path,symbol)) return;
 mkdir(cfg.storage.model_directory,0700); FILE *f=fopen(path,"wb"); long long stamp=time(NULL);
 if(f) { fwrite(&stamp,sizeof stamp,1,f); fwrite(models,sizeof models,1,f); fclose(f); }
}
static int prepare_model(const char *symbol) {
 if(model_load(symbol)) return 1;
 if(!fit(n)) return 0;
 model_save(symbol); return 1;
}
static Prediction predict(const char *symbol,int i) {
 Prediction p={0}; snprintf(p.symbol,sizeof p.symbol,"%s",symbol);
 p.raw_up=raw(&models[0],i); p.raw_down=raw(&models[1],i);
 p.up=prob(&models[0],i); p.down=prob(&models[1],i); p.side=p.down>p.up;
 p.probability=fmax(p.up,p.down); p.price=bars[i].c; p.time=bars[i].t;
 p.precision=models[0].precision; p.signals=models[0].signals; p.cal=models[0].cal;
 p.expected=(p.probability*TP-(1-p.probability)*SL-2*(cfg.execution.taker_fee_rate+cfg.execution.slippage_rate))*cfg.execution.notional_fraction;
 return p;
}
static int eligible(Prediction p) {
 return p.probability>=cfg.model.min_entry_probability && p.expected>=cfg.execution.min_expected_return_on_equity &&
 p.cal>=cfg.model.min_calibration_samples && p.signals>=cfg.model.min_validation_trades &&
 p.precision>=cfg.model.min_validation_precision;
}
