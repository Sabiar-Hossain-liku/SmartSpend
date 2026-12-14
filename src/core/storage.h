#ifndef STORAGE_H
#define STORAGE_H

#include "common.h"

void setStorageUser(const char *username);
int  loadTransactions(TransactionList *list);
int  saveTransactions(const TransactionList *list);
int  loadBudgets(BudgetList *list);
int  saveBudgets(const BudgetList *list);
int  loadHistory(HistoryList *hist);
int  saveHistory(const HistoryList *hist);

#endif /* STORAGE_H */
