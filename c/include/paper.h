#ifndef PAPER_H
#define PAPER_H
#define PAPERBOT_VERSION "2.0.0-c"
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <time.h>
#include <errno.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>
#include "sqlite3.h"
#include "yaml.h"
#define N 50000
#define F 13
#define R 150
#define DEPTH 4
#define NODES 31
#define MAXSYM 512
#define STR 512
typedef struct { long long t; double o,h,l,c,v,b,volume,trades,taker_base; } Bar;
typedef struct { double x[F]; int y[2],valid; } Row;
typedef struct { int f; double cut,val; } Node;
typedef struct { Node tree[R][NODES]; double base,a,b,precision; int signals,cal; } Model;
typedef struct {
 char base_url[STR],interval[24],quote_asset[24],allow[MAXSYM][32],deny[MAXSYM][32];
 int history_bars,universe_size,download_workers,incremental_bars,universe_refresh_minutes,na,nd,exclude_peg_like;
 double peg_price_min,peg_price_max,peg_max_atr_pct;
} BinanceConfig;
typedef struct {
 int horizon_bars,min_training_rows,min_calibration_samples,min_validation_trades,random_state,retrain_minutes,
 prefilter_size,model_workers,backtest_training_days,backtest_retrain_days,backtest_universe_size;
 double take_profit_pct,stop_loss_pct,min_entry_probability,validation_signal_threshold,
 calibration_fraction,test_fraction,min_validation_precision;
} ModelConfig;
typedef struct {
 double initial_capital,notional_fraction,taker_fee_rate,slippage_rate,maintenance_margin_rate,
 funding_rate_per_8h,min_expected_return_on_equity,liquidation_penalty_rate;
 int leverage,scan_seconds,max_position_bars;
} ExecutionConfig;
typedef struct { int enabled; char bot_token[256],chat_id[64]; } TelegramConfig;
typedef struct { char database[STR],model_directory[STR],report_directory[STR]; } StorageConfig;
typedef struct { BinanceConfig binance; ModelConfig model; ExecutionConfig execution; TelegramConfig telegram; StorageConfig storage; } Config;
typedef struct {
 char symbol[32]; int side,bars_open; double entry,quantity,notional,margin,tp,sl,liq,probability,expected,entry_fee;
 long long opened_at,last;
} Position;
typedef struct {
 char symbol[32]; int side,cal,signals; double raw_up,raw_down,up,down,probability,expected,precision,price;
 long long time;
} Prediction;
#endif
