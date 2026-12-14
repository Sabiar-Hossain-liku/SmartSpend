/*
 * cli_main.c — Standalone console entry point for SmartSpend.
 *
 * Runs 100% in the terminal across Windows, Linux, and macOS.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "auth.h"
#include "transaction.h"
#include "category.h"
#include "insights.h"
#include "budget.h"
#include "storage.h"
#include "history.h"
#include "export.h"
#include "cli.h"
#include "secure_storage.h"

/* Standalone CLI entry point: migrate data, authenticate user, and run the menu loop. */
int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    if (!migrateDataDirectory())
        return 1;

    while (1) {
        User currentUser;
        if (!runAuthCli(&currentUser)) {
            break;
        }

        setStorageUser(currentUser.username);

        TransactionList txns;
        BudgetList      budgets;
        HistoryList     history;
        char            categories[MAX_CATEGORIES][MAX_CAT_LEN];
        int             catCount = 0;

        initList(&txns);
        initHistory(&history);
        budgets.count = 0;

        loadTransactions(&txns);
        loadBudgets(&budgets);
        loadHistory(&history);
        backfillHistory(&history, &txns);

        initCategories(categories, &catCount);
        collectCategories(&txns, categories, &catCount);

        /* Process automated recurring bills for month rollover */
        int beforeRec = txns.count;
        applyRecurring(&txns);
        for (int i = beforeRec; i < txns.count; i++) {
            char details[MAX_DETAIL_LEN];
            snprintf(details, sizeof(details),
                     "Auto-generated recurring expense (Tk %.2f)",
                     txns.items[i].amount);
            recordHistory(&history, txns.items[i].id, "RECURRING",
                          &txns.items[i], details);
        }
        saveTransactions(&txns);
        saveHistory(&history);

        int relogin = runCliMenu(&currentUser, &txns, &budgets, &history,
                                 categories, &catCount);

        freeList(&txns);
        freeHistory(&history);

        if (!relogin) break;
    }

    return 0;
}
