# Probability Paper Bot — C

A paper-only Binance USDT perpetuals research simulator. The project uses public market data and never submits real orders. The original Python sources remain available in the Git history.

## Build and test

On macOS or Linux, install a C compiler or Zig. The build includes SQLite and libyaml source. Public data requests require `/usr/bin/curl`.

```sh
cd c
./build.sh
./paper test
./paper demo
./paper demo-backtest
```

The included build script can use the workspace’s Apple Silicon Zig compiler when present. Otherwise it uses Zig on the command path or the system C compiler. The executable is generated locally and is excluded from Git.

## Run with market data

From the project root, copy the example configuration and run the C runner.

```sh
cp config.example.yml config.yml
./c/run.sh once --config ../config.yml
./c/run.sh run --config ../config.yml
./c/run.sh backtest --config ../config.yml
```

The runner changes into `c/` before invoking the program. You can also choose one symbol.

```sh
./c/run.sh once BTCUSDT
./c/run.sh backtest BTCUSDT
```

Without an explicit config, the program looks for `config.yml` and then `config.example.yml` in the project. Relative storage paths are resolved from the configuration directory. Stop continuous mode with Ctrl+C.

The first scan downloads up to 180 days of candles for 100 contracts. Downloads and model training use separate worker processes. Subsequent scans reuse SQLite data and saved C models. A full scan and backtest can take substantial time.

## Forecast and execution

The simulator builds 13 features from closed candles, including returns, EMA gap, RSI, ATR, volume, candle shape, taker-buy ratio, and time of day. It trains separate directional boosted-tree models, calibrates them on a later time segment, and evaluates a final validation segment. Same-candle TP and SL collisions count as failures.

Entry requires the configured probability, validation precision and sample counts, and positive expected return after fees and slippage. At most one paper position is open. The execution simulator includes take profit, stop loss, estimated isolated liquidation, time exits, fees, slippage, and liquidation penalties.

The default $450 account uses $450 notional at 100× leverage, with about $4.50 isolated margin. The estimated liquidation distance is about 0.6% at a 0.4% maintenance margin rate. These are simplified estimates. Funding, order-book spreads, queue position, and changing exchange risk tiers are not modeled.

## Configuration and storage

The original YAML configuration keys are supported in `config.example.yml`. The bot uses public Binance endpoints for exchange information, 24-hour volume, and klines. No Binance API keys are needed.

SQLite stores candles, account state, trades, and unique predictions. Outcomes are resolved when the configured horizon has elapsed. Model files are saved under `models/`. Walk-forward backtests write trade CSV, equity CSV, and summary JSON files under `reports/`. These paths can be changed in YAML.

## Optional Telegram alerts

1. Open [@BotFather](https://t.me/BotFather) and send `/newbot`.
2. Open your new bot and send `/start`.
3. From the project root, run `./c/setup-telegram.sh`. Enter the token at the hidden prompt. Leave the chat ID blank to look it up.
4. Use `./c/run.sh` to load the local `.env` settings.

The setup file is ignored by Git and stored with owner-only permissions. You may also set `TELEGRAM_BOT_TOKEN` and `TELEGRAM_CHAT_ID` in the environment and enable Telegram in YAML. The runner loads `.env` if present. Never commit a token.

## Source map

| Original Python file | C implementation |
|---|---|
| `__init__.py` | Version in `c/include/paper.h` |
| `cli.py` | `c/src/main.c` |
| `config.py` | `c/src/config.c` |
| `binance.py` | `c/src/market.c`, `c/src/json.c` |
| `model.py` | `c/src/model.c` |
| `execution.py` | `c/src/execution.c` |
| `notify.py` | `c/src/execution.c` |
| `storage.py` | `c/src/storage.c` |
| `bot.py` | `c/src/bot.c`, `c/src/workers.c` |
| `backtest.py` | `c/src/backtest.c` |
| `tests/test_core.py` | `c/src/tests.c` |

## Numerical and operational differences

The C model implements its own gradient boosting and logistic calibration. Its split selection differs from scikit-learn’s histogram implementation, so probabilities and trades can differ. C model files are not compatible with joblib. The implementation uses closed candles only and purges the label horizon at chronological split boundaries. The configured worker counts are capped at 32 processes. Data fetching retrieves all missing closed candles in pages.

The simulator is for research. Historical calibration and backtests do not establish future profitability.
