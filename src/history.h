#ifndef HISTORY_H
#define HISTORY_H

#include "common.h"

void initHistory(HistoryList *hist);
void freeHistory(HistoryList *hist);
int  recordHistory(HistoryList *hist, int txId, const char *action,
                   const Transaction *tx, const char *details);
int  recordEditHistory(HistoryList *hist, const Transaction *before,
                       const Transaction *after);
int  getEntryHistory(const HistoryList *hist, int txId,
                     HistoryEntry *out, int maxOut);
void backfillHistory(HistoryList *hist, const TransactionList *txns);

#endif /* HISTORY_H */
