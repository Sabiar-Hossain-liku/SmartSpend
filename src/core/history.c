#include "history.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* Allocate initial storage for a transaction history list. */
void initHistory(HistoryList *hist) {
    hist->items    = malloc(INITIAL_CAP * sizeof(HistoryEntry));
    hist->count    = 0;
    hist->capacity = (hist->items != NULL) ? INITIAL_CAP : 0;
}

/* Free a history list's buffer and reset its counters. */
void freeHistory(HistoryList *hist) {
    free(hist->items);
    hist->items    = NULL;
    hist->count    = 0;
    hist->capacity = 0;
}

/* Append an audit history entry for a transaction action. */
int recordHistory(HistoryList *hist, int txId, const char *action,
                  const Transaction *tx, const char *details) {
    if (hist == NULL) return 0;

    if (hist->count >= hist->capacity) {
        int newCap = (hist->capacity > 0) ? hist->capacity * 2 : INITIAL_CAP;
        HistoryEntry *tmp = realloc(hist->items, newCap * sizeof(HistoryEntry));
        if (tmp == NULL) return 0;
        hist->items    = tmp;
        hist->capacity = newCap;
    }

    HistoryEntry *e = &hist->items[hist->count];
    e->txId      = txId;
    e->timestamp = time(NULL);

    strncpy(e->action, action ? action : "EVENT", MAX_ACTION_LEN - 1);
    e->action[MAX_ACTION_LEN - 1] = '\0';

    if (tx != NULL) {
        e->amount      = tx->amount;
        e->isRecurring = tx->isRecurring;
        strncpy(e->description, tx->description, MAX_DESC_LEN - 1);
        e->description[MAX_DESC_LEN - 1] = '\0';
        strncpy(e->category, tx->category, MAX_CAT_LEN - 1);
        e->category[MAX_CAT_LEN - 1] = '\0';
    } else {
        e->amount         = 0.0;
        e->isRecurring    = 0;
        e->description[0] = '\0';
        e->category[0]    = '\0';
    }

    strncpy(e->details, details ? details : "", MAX_DETAIL_LEN - 1);
    e->details[MAX_DETAIL_LEN - 1] = '\0';

    hist->count++;
    return 1;
}

/* Append a change description segment separated by "; " to buf. */
static void appendDetail(char *buf, int maxLen, const char *part) {
    int cur = (int)strlen(buf);
    if (cur > 0 && cur < maxLen - 3) {
        strncat(buf, "; ", maxLen - cur - 1);
        cur = (int)strlen(buf);
    }
    if (cur < maxLen - 1) {
        strncat(buf, part, maxLen - cur - 1);
    }
}

/* Record an EDITED event describing what changed between before and after. */
int recordEditHistory(HistoryList *hist, const Transaction *before,
                      const Transaction *after) {
    if (before == NULL || after == NULL) return 0;

    char details[MAX_DETAIL_LEN] = {0};
    char part[320];

    if (strcmp(before->description, after->description) != 0) {
        snprintf(part, sizeof(part), "Desc: '%s' -> '%s'",
                 before->description, after->description);
        appendDetail(details, sizeof(details), part);
    }
    if (strcmp(before->category, after->category) != 0) {
        snprintf(part, sizeof(part), "Cat: %s -> %s",
                 before->category, after->category);
        appendDetail(details, sizeof(details), part);
    }
    if (fabs(before->amount - after->amount) > 0.005) {
        snprintf(part, sizeof(part), "Amount: Tk %.2f -> Tk %.2f",
                 before->amount, after->amount);
        appendDetail(details, sizeof(details), part);
    }
    if (before->date != after->date) {
        char d1[16], d2[16];
        formatDate(before->date, d1, sizeof(d1));
        formatDate(after->date,  d2, sizeof(d2));
        if (strcmp(d1, d2) != 0) {
            snprintf(part, sizeof(part), "Date: %s -> %s", d1, d2);
            appendDetail(details, sizeof(details), part);
        }
    }
    if (before->isRecurring != after->isRecurring) {
        snprintf(part, sizeof(part), "Recurring: %s -> %s",
                 before->isRecurring ? "Yes" : "No",
                 after->isRecurring  ? "Yes" : "No");
        appendDetail(details, sizeof(details), part);
    }

    if (details[0] == '\0') {
        strncpy(details, "Entry saved (no field changes)", sizeof(details) - 1);
    }

    return recordHistory(hist, after->id, "EDITED", after, details);
}

/* Return up to maxOut history entries matching txId. */
int getEntryHistory(const HistoryList *hist, int txId,
                    HistoryEntry *out, int maxOut) {
    if (hist == NULL || out == NULL || maxOut <= 0) return 0;

    int found = 0;
    for (int i = 0; i < hist->count && found < maxOut; i++) {
        if (hist->items[i].txId == txId) {
            out[found++] = hist->items[i];
        }
    }
    return found;
}

/* Ensure every existing transaction has at least an initial history entry. */
void backfillHistory(HistoryList *hist, const TransactionList *txns) {
    if (hist == NULL || txns == NULL) return;

    for (int i = 0; i < txns->count; i++) {
        const Transaction *t = &txns->items[i];
        int hasAny = 0;
        for (int j = 0; j < hist->count; j++) {
            if (hist->items[j].txId == t->id) {
                hasAny = 1;
                break;
            }
        }
        if (!hasAny) {
            char details[MAX_DETAIL_LEN];
            snprintf(details, sizeof(details),
                     "Initial entry recorded (Tk %.2f in %s)",
                     t->amount, t->category);
            if (recordHistory(hist, t->id, "CREATED", t, details)) {
                hist->items[hist->count - 1].timestamp = t->date;
            }
        }
    }
}
