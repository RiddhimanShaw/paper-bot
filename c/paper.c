/* C implementation of the original paper-only research bot. */
#include "include/paper.h"
#include <stdarg.h>
#include <sys/wait.h>
static Config cfg;
#include "src/config.c"
#include "src/json.c"
#include "src/model.c"
#include "src/storage.c"
#include "src/market.c"
#include "src/workers.c"
#include "src/execution.c"
#include "src/bot.c"
#include "src/backtest.c"
#include "src/tests.c"
#include "src/main.c"
