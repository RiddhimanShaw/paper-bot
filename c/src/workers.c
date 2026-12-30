/* Separate processes keep each model's working arrays independent. */
static void child_database(void) {
 if(db) sqlite3_close(db);
 db=NULL;
 if(sqlite3_open(cfg.storage.database,&db)!=SQLITE_OK) _exit(1);
 sqlite3_busy_timeout(db,30000);
}
typedef struct { pid_t pid; int index; } Worker;
static void reap_worker(Asset *items,Worker *pool,int *active) {
 int status=0; pid_t pid;
 do { pid=waitpid(-1,&status,0); } while(pid<0 && errno==EINTR);
 if(pid<0) { *active=0; return; }
 for(int i=0;i<*active;i++) if(pool[i].pid==pid) {
  items[pool[i].index].ok=WIFEXITED(status) && WEXITSTATUS(status)==0;
  pool[i]=pool[--*active]; return;
 }
}
static void work_symbols(Asset *items,int count,int workers,int training) {
 if(workers<1) workers=1;
 if(workers>32) workers=32;
 Worker pool[32]; int active=0;
 for(int j=0;j<count;j++) {
  items[j].ok=0;
  if(workers==1) {
   items[j].ok=training?(load_bars(items[j].sym) && ready()>=0 && prepare_model(items[j].sym)):update_market(items[j].sym);
   continue;
  }
  fflush(NULL); pid_t pid=fork();
  if(pid==0) {
   child_database(); int ok;
   if(training) ok=load_bars(items[j].sym) && ready()>=0 && prepare_model(items[j].sym);
   else ok=update_market(items[j].sym);
   sqlite3_close(db); _exit(ok?0:1);
  }
  if(pid<0) items[j].ok=training?(load_bars(items[j].sym) && ready()>=0 && prepare_model(items[j].sym)):update_market(items[j].sym);
  else { pool[active++]=(Worker){pid,j}; if(active>=workers) reap_worker(items,pool,&active); }
 }
 while(active>0) reap_worker(items,pool,&active);
}
