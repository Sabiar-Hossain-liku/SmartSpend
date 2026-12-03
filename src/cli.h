#ifndef CLI_H
#define CLI_H

#include "common.h"

/* Prompts for login or registration. Returns 1 on success, 0 on exit. */
int runAuthCli(User *outUser);

/* Runs interactive terminal menu. Returns 1 to logout/switch user, 0 to exit. */
int runCliMenu(const User *user, TransactionList *list, BudgetList *budgets,
               HistoryList *history, char categories[][MAX_CAT_LEN],
               int *catCount);

#endif /* CLI_H */
