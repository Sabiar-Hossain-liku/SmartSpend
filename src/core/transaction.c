#include "transaction.h"
#include <stdlib.h>
#include <string.h>

static int nextId = 1;

/* Set the ID counter used when assigning IDs to newly added transactions. */
void setNextId(int n) {
    nextId = n;
}

/* Allocate initial storage for a transaction list. */
void initList(TransactionList *list) {
    list->items    = malloc(INITIAL_CAP * sizeof(Transaction));
    list->count    = 0;
    list->capacity = (list->items != NULL) ? INITIAL_CAP : 0;
}

/* Free a transaction list's buffer and reset its fields. */
void freeList(TransactionList *list) {
    free(list->items);
    list->items    = NULL;
    list->count    = 0;
    list->capacity = 0;
}

/* Append a new transaction to the list, growing capacity if needed. */
int addTransaction(TransactionList *list, const char *desc, const char *cat,
                   double amount, time_t date, int isRecurring) {
    if (list->count >= list->capacity) {
        int newCap = (list->capacity > 0) ? list->capacity * 2 : INITIAL_CAP;
        Transaction *tmp = realloc(list->items, newCap * sizeof(Transaction));
        if (tmp == NULL) return 0;
        list->items    = tmp;
        list->capacity = newCap;
    }

    Transaction *t = &list->items[list->count];
    t->id          = nextId++;
    t->amount      = amount;
    t->date        = date;
    t->isRecurring = isRecurring;

    strncpy(t->description, desc ? desc : "", MAX_DESC_LEN - 1);
    t->description[MAX_DESC_LEN - 1] = '\0';

    strncpy(t->category, cat ? cat : "Other", MAX_CAT_LEN - 1);
    t->category[MAX_CAT_LEN - 1] = '\0';

    list->count++;
    return 1;
}

/* Update the fields of an existing transaction by ID; returns 1 if found. */
int updateTransaction(TransactionList *list, int id, const char *desc,
                      const char *cat, double amount, time_t date,
                      int isRecurring) {
    Transaction *t = findTransaction(list, id);
    if (t == NULL) return 0;

    t->amount      = amount;
    t->date        = date;
    t->isRecurring = isRecurring;

    strncpy(t->description, desc ? desc : "", MAX_DESC_LEN - 1);
    t->description[MAX_DESC_LEN - 1] = '\0';

    strncpy(t->category, cat ? cat : "Other", MAX_CAT_LEN - 1);
    t->category[MAX_CAT_LEN - 1] = '\0';
    return 1;
}

/* Remove a transaction by ID and shift remaining items; returns 1 if found. */
int deleteTransaction(TransactionList *list, int id) {
    for (int i = 0; i < list->count; i++) {
        if (list->items[i].id == id) {
            for (int j = i; j < list->count - 1; j++)
                list->items[j] = list->items[j + 1];
            list->count--;
            return 1;
        }
    }
    return 0;
}

/* Return a pointer to the transaction with the given ID, or NULL if not found. */
Transaction *findTransaction(TransactionList *list, int id) {
    for (int i = 0; i < list->count; i++) {
        if (list->items[i].id == id)
            return &list->items[i];
    }
    return NULL;
}
