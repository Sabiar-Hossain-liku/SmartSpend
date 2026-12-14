#include "storage.h"
#include "secure_storage.h"
#include "transaction.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static char g_txFile[256]      = DATA_FILE;
static char g_budgetFile[256]  = BUDGET_FILE;
static char g_historyFile[256] = HISTORY_FILE;

/* Set active data file paths scoped to the given username (or default). */
void setStorageUser(const char *username) {
    if (username != NULL && username[0] != '\0') {
        snprintf(g_txFile,      sizeof(g_txFile),      "data/u_%s_transactions.dat", username);
        snprintf(g_budgetFile,  sizeof(g_budgetFile),  "data/u_%s_budgets.dat",      username);
        snprintf(g_historyFile, sizeof(g_historyFile), "data/u_%s_history.dat",      username);
    } else {
        strncpy(g_txFile,      DATA_FILE,    sizeof(g_txFile) - 1);
        strncpy(g_budgetFile,  BUDGET_FILE,  sizeof(g_budgetFile) - 1);
        strncpy(g_historyFile, HISTORY_FILE, sizeof(g_historyFile) - 1);
        g_txFile[sizeof(g_txFile) - 1]           = '\0';
        g_budgetFile[sizeof(g_budgetFile) - 1]   = '\0';
        g_historyFile[sizeof(g_historyFile) - 1] = '\0';
    }
}

/* Create the data/ directory if it does not already exist. */
static void ensureDataDir(void) {
    /* Create data/ silently if it does not exist */
    system("if not exist data mkdir data 2>nul");
}

/* Return the next newline-delimited line from *cursor and advance *cursor. */
static char *nextLine(char **cursor) {
    if (cursor == NULL || *cursor == NULL) return NULL;

    char *line = *cursor;
    char *newline = strchr(line, '\n');
    if (newline != NULL) {
        *newline = '\0';
        *cursor = newline + 1;
    } else {
        *cursor = NULL;
    }

    size_t length = strlen(line);
    if (length > 0 && line[length - 1] == '\r')
        line[length - 1] = '\0';
    return line;
}

/* Append a printf-formatted string to a dynamically growing heap buffer. */
static int appendFormatted(char **buffer, size_t *length, size_t *capacity,
                           const char *format, ...) {
    va_list args, measureArgs;
    va_start(args, format);
    va_copy(measureArgs, args);
    int formattedLength = vsnprintf(NULL, 0, format, measureArgs);
    va_end(measureArgs);
    if (formattedLength < 0) {
        va_end(args);
        return 0;
    }

    size_t needed = *length + (size_t)formattedLength + 1;
    if (needed < *length) {
        va_end(args);
        return 0;
    }
    if (needed > *capacity) {
        size_t newCapacity = *capacity ? *capacity : 256;
        while (newCapacity < needed) {
            if (newCapacity > (size_t)-1 / 2) {
                newCapacity = needed;
                break;
            }
            newCapacity *= 2;
        }
        char *expanded = (char *)realloc(*buffer, newCapacity);
        if (expanded == NULL) {
            va_end(args);
            return 0;
        }
        *buffer = expanded;
        *capacity = newCapacity;
    }

    vsnprintf(*buffer + *length, *capacity - *length, format, args);
    va_end(args);
    *length += (size_t)formattedLength;
    return 1;
}

/* Copy a string while replacing pipe and newline characters with spaces. */
static void sanitizePipe(const char *src, char *dst, int maxLen) {
    int j = 0;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (int i = 0; src[i] != '\0' && j < maxLen - 1; i++) {
        char c = src[i];
        if (c == '|' || c == '\n' || c == '\r') c = ' ';
        dst[j++] = c;
    }
    dst[j] = '\0';
}

/* Load and decrypt the active user's transactions from storage. */
int loadTransactions(TransactionList *list) {
    setNextId(1);
    char *contents;
    size_t contentsLen;
    int status = readSecureFile(g_txFile, &contents, &contentsLen);
    (void)contentsLen;
    if (status != SECURE_FILE_OK)
        return status == SECURE_FILE_MISSING ? 0 : -1;

    char *cursor = contents;
    char *line;
    int maxId = 0;

    while ((line = nextLine(&cursor)) != NULL) {
        int    id, isRecurring;
        double amount;
        long long dateLL;
        char desc[MAX_DESC_LEN] = {0};
        char cat[MAX_CAT_LEN]   = {0};

        /* Format: id,dateLL,amount,isRecurring,category,description */
        if (sscanf(line, "%d,%lld,%lf,%d,", &id, &dateLL, &amount, &isRecurring) != 4)
            continue;

        /* Find the 4th and 5th comma to split category and description */
        int commas = 0, catStart = -1, descStart = -1;
        for (int i = 0; line[i] != '\0'; i++) {
            if (line[i] == ',') {
                commas++;
                if (commas == 4) catStart = i + 1;
                if (commas == 5) { descStart = i + 1; break; }
            }
        }
        if (catStart < 0) continue;

        if (descStart >= 0) {
            int catLen = descStart - catStart - 1;
            if (catLen >= MAX_CAT_LEN) catLen = MAX_CAT_LEN - 1;
            strncpy(cat, line + catStart, catLen);
            cat[catLen] = '\0';

            char *dp  = line + descStart;
            int   dLen = (int)strlen(dp);
            while (dLen > 0 && (dp[dLen-1] == '\n' || dp[dLen-1] == '\r')) dLen--;
            if (dLen >= MAX_DESC_LEN) dLen = MAX_DESC_LEN - 1;
            strncpy(desc, dp, dLen);
            desc[dLen] = '\0';
        } else {
            char *cp  = line + catStart;
            int   cLen = (int)strlen(cp);
            while (cLen > 0 && (cp[cLen-1] == '\n' || cp[cLen-1] == '\r')) cLen--;
            if (cLen >= MAX_CAT_LEN) cLen = MAX_CAT_LEN - 1;
            strncpy(cat, cp, cLen);
            cat[cLen] = '\0';
        }

        addTransaction(list, desc, cat, amount, (time_t)dateLL, isRecurring);
        list->items[list->count - 1].id = id;
        if (id > maxId) maxId = id;
    }
    free(contents);
    setNextId(maxId + 1);
    return 1;
}

/* Serialize and encrypt the active user's transactions to storage. */
int saveTransactions(const TransactionList *list) {
    ensureDataDir();
    char *contents = NULL;
    size_t contentsLen = 0, capacity = 0;

    for (int i = 0; i < list->count; i++) {
        const Transaction *t = &list->items[i];
        if (!appendFormatted(&contents, &contentsLen, &capacity,
                             "%d,%lld,%.2f,%d,%s,%s\n",
                             t->id, (long long)t->date, t->amount,
                             t->isRecurring, t->category, t->description)) {
            free(contents);
            return 0;
        }
    }
    int status = writeSecureFile(g_txFile, contents, contentsLen);
    free(contents);
    return status == SECURE_FILE_OK;
}

/* Load and decrypt the active user's category budgets from storage. */
int loadBudgets(BudgetList *list) {
    list->count = 0;
    char *contents;
    size_t contentsLen;
    int status = readSecureFile(g_budgetFile, &contents, &contentsLen);
    (void)contentsLen;
    if (status != SECURE_FILE_OK)
        return status == SECURE_FILE_MISSING ? 0 : -1;

    char *cursor = contents;
    char *line;
    while ((line = nextLine(&cursor)) != NULL && list->count < MAX_CATEGORIES) {
        char   cat[MAX_CAT_LEN];
        double lim;
        if (sscanf(line, "%31[^,],%lf", cat, &lim) == 2) {
            strncpy(list->items[list->count].category, cat, MAX_CAT_LEN - 1);
            list->items[list->count].category[MAX_CAT_LEN - 1] = '\0';
            list->items[list->count].limit = lim;
            list->count++;
        }
    }
    free(contents);
    return 1;
}

/* Serialize and encrypt the active user's category budgets to storage. */
int saveBudgets(const BudgetList *list) {
    ensureDataDir();
    char *contents = NULL;
    size_t contentsLen = 0, capacity = 0;

    for (int i = 0; i < list->count; i++) {
        if (!appendFormatted(&contents, &contentsLen, &capacity, "%s,%.2f\n",
                             list->items[i].category, list->items[i].limit)) {
            free(contents);
            return 0;
        }
    }

    int status = writeSecureFile(g_budgetFile, contents, contentsLen);
    free(contents);
    return status == SECURE_FILE_OK;
}

/* Load and decrypt the active user's entry change history from storage. */
int loadHistory(HistoryList *hist) {
    if (hist == NULL) return 0;
    char *contents;
    size_t contentsLen;
    int status = readSecureFile(g_historyFile, &contents, &contentsLen);
    (void)contentsLen;
    if (status != SECURE_FILE_OK)
        return status == SECURE_FILE_MISSING ? 0 : -1;

    char *cursor = contents;
    char *line;
    while ((line = nextLine(&cursor)) != NULL) {
        /* Split 8 pipe-delimited fields:
           txId|timestamp|action|amount|isRecurring|category|description|details */
        char *fields[8];
        int count = 0;
        char *cur = line;
        fields[count++] = cur;
        while (count < 8) {
            char *sep = strchr(cur, '|');
            if (!sep) break;
            *sep = '\0';
            cur = sep + 1;
            fields[count++] = cur;
        }
        if (count < 8) continue;

        if (hist->count >= hist->capacity) {
            int newCap = (hist->capacity > 0) ? hist->capacity * 2 : INITIAL_CAP;
            HistoryEntry *tmp = realloc(hist->items, newCap * sizeof(HistoryEntry));
            if (tmp == NULL) break;
            hist->items    = tmp;
            hist->capacity = newCap;
        }

        HistoryEntry *e = &hist->items[hist->count];
        e->txId        = atoi(fields[0]);
        e->timestamp   = (time_t)atoll(fields[1]);
        strncpy(e->action, fields[2], MAX_ACTION_LEN - 1);
        e->action[MAX_ACTION_LEN - 1] = '\0';
        e->amount      = atof(fields[3]);
        e->isRecurring = atoi(fields[4]);
        strncpy(e->category, fields[5], MAX_CAT_LEN - 1);
        e->category[MAX_CAT_LEN - 1] = '\0';
        strncpy(e->description, fields[6], MAX_DESC_LEN - 1);
        e->description[MAX_DESC_LEN - 1] = '\0';
        strncpy(e->details, fields[7], MAX_DETAIL_LEN - 1);
        e->details[MAX_DETAIL_LEN - 1] = '\0';

        hist->count++;
    }
    free(contents);
    return 1;
}

/* Serialize and encrypt the active user's entry change history to storage. */
int saveHistory(const HistoryList *hist) {
    if (hist == NULL) return 0;
    ensureDataDir();
    char *contents = NULL;
    size_t contentsLen = 0, capacity = 0;

    for (int i = 0; i < hist->count; i++) {
        const HistoryEntry *e = &hist->items[i];
        char act[MAX_ACTION_LEN], cat[MAX_CAT_LEN];
        char desc[MAX_DESC_LEN], det[MAX_DETAIL_LEN];

        sanitizePipe(e->action,      act,  sizeof(act));
        sanitizePipe(e->category,    cat,  sizeof(cat));
        sanitizePipe(e->description, desc, sizeof(desc));
        sanitizePipe(e->details,     det,  sizeof(det));

        if (!appendFormatted(&contents, &contentsLen, &capacity,
                             "%d|%lld|%s|%.2f|%d|%s|%s|%s\n",
                             e->txId, (long long)e->timestamp, act,
                             e->amount, e->isRecurring, cat, desc, det)) {
            free(contents);
            return 0;
        }
    }
    int status = writeSecureFile(g_historyFile, contents, contentsLen);
    free(contents);
    return status == SECURE_FILE_OK;
}
