#ifndef COMMON_H
#define COMMON_H

#include <time.h>

#define MAX_DESC_LEN     128
#define MAX_CAT_LEN      32
#define MAX_CATEGORIES   20
#define INITIAL_CAP      64
#define MAX_USERNAME_LEN 32
#define MAX_NAME_LEN     64
#define MAX_EMAIL_LEN    96
#define MAX_CODE_LEN     16
#define MAX_HASH_LEN     32
#define MAX_ACTION_LEN   16
#define MAX_DETAIL_LEN   192
#define DATA_FILE        "data/transactions.dat"
#define BUDGET_FILE      "data/budgets.dat"
#define HISTORY_FILE     "data/history.dat"
#define USERS_FILE       "data/users.dat"
#define MAIL_OUTBOX_FILE "data/mail_outbox.txt"
#define SMTP_CONFIG_FILE "data/smtp.cfg"

typedef struct {
    int    id;
    char   description[MAX_DESC_LEN];
    char   category[MAX_CAT_LEN];
    double amount;
    time_t date;
    int    isRecurring;
} Transaction;

typedef struct {
    char   category[MAX_CAT_LEN];
    double limit;
} Budget;

typedef struct {
    Transaction *items;
    int          count;
    int          capacity;
} TransactionList;

typedef struct {
    Budget items[MAX_CATEGORIES];
    int    count;
} BudgetList;

typedef struct {
    char   username[MAX_USERNAME_LEN];
    char   displayName[MAX_NAME_LEN];
    char   email[MAX_EMAIL_LEN];
    char   passwordHash[MAX_HASH_LEN];
    int    isVerified;
    char   verifyCode[MAX_CODE_LEN];
    time_t createdAt;
} User;

typedef struct {
    int    txId;
    time_t timestamp;
    char   action[MAX_ACTION_LEN];
    char   description[MAX_DESC_LEN];
    char   category[MAX_CAT_LEN];
    double amount;
    int    isRecurring;
    char   details[MAX_DETAIL_LEN];
} HistoryEntry;

typedef struct {
    HistoryEntry *items;
    int           count;
    int           capacity;
} HistoryList;

/* Date utilities shared across modules */
void formatDate(time_t t, char *buf, int bufLen);
void formatDateTime(time_t t, char *buf, int bufLen);
int  sameMonth(time_t a, time_t b);
int  inMonth(time_t t, int month, int year);

#endif /* COMMON_H */
