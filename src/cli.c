#include "cli.h"
#include "auth.h"
#include "transaction.h"
#include "category.h"
#include "insights.h"
#include "budget.h"
#include "storage.h"
#include "history.h"
#include "export.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void readLine(char *buf, int maxLen) {
    if (fgets(buf, maxLen, stdin) == NULL) {
        buf[0] = '\0';
        return;
    }
    int len = (int)strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
        buf[--len] = '\0';
    }
}

static int promptVerifyEmailCli(User *outUser, const char *userOrEmail,
                                int sentViaSmtp) {
    char code[32];
    char err[128];

    printf("\n--- Verify Email Address ---\n");
    if (sentViaSmtp) {
        printf("A 6-digit verification code was emailed to you.\n");
    } else {
        printf("Verification mail saved to: %s\n", getOutboxFile());
        printf("(Configure option [4] SMTP Mail to send real emails.)\n");
    }

    while (1) {
        printf("Enter 6-digit code (or 'resend' / 'cancel'): ");
        readLine(code, sizeof(code));

        if (strcmp(code, "cancel") == 0 || strcmp(code, "0") == 0) {
            return 0;
        }
        if (strcmp(code, "resend") == 0) {
            int smtpOk = 0;
            if (resendVerificationCode(userOrEmail, &smtpOk, err, sizeof(err))) {
                printf("New verification code sent (%s).\n",
                       smtpOk ? "emailed via SMTP" : getOutboxFile());
            } else {
                printf("Resend failed: %s\n", err);
            }
            continue;
        }
        if (verifyUserEmail(userOrEmail, code, outUser, err, sizeof(err))) {
            printf("Email verified! Signed in as %s (@%s).\n",
                   outUser->displayName, outUser->username);
            return 1;
        }
        printf("Verification failed: %s\n", err);
    }
}

static void configureSmtpCli(void) {
    char host[128], portStr[16], sender[MAX_EMAIL_LEN], pass[128];
    printf("\n--- Optional SMTP Mail Setup ---\n");
    printf("SMTP Host [smtp.gmail.com]: ");
    readLine(host, sizeof(host));
    if (host[0] == '\0') strncpy(host, "smtp.gmail.com", sizeof(host) - 1);

    printf("SMTP Port [587]: ");
    readLine(portStr, sizeof(portStr));
    int port = (portStr[0] != '\0') ? atoi(portStr) : 587;

    printf("Sender Email: ");
    readLine(sender, sizeof(sender));

    printf("App Password: ");
    readLine(pass, sizeof(pass));

    if (saveSmtpConfig(host, port, sender, pass)) {
        printf("SMTP settings saved to %s.\n", SMTP_CONFIG_FILE);
    } else {
        printf("Failed to save SMTP settings (check all fields).\n");
    }
}

int runAuthCli(User *outUser) {
    char choiceStr[16];

    while (1) {
        printf("\n=====================================================\n");
        printf("         SmartSpend - Account Authentication         \n");
        printf("=====================================================\n");
        printf("  [1] Login (Username or Email)\n");
        printf("  [2] Register New Account (with Email Verify)\n");
        printf("  [3] Verify Pending Email Code\n");
        printf("  [4] SMTP Mail Settings (%s)\n",
               hasSmtpConfig() ? "Configured" : "Local Outbox");
        printf("  [0] Exit\n");
        printf("=====================================================\n");
        printf("Enter your choice [0-4]: ");
        readLine(choiceStr, sizeof(choiceStr));

        if (choiceStr[0] == '0') {
            return 0;
        } else if (choiceStr[0] == '1') {
            char loginId[MAX_EMAIL_LEN];
            char password[64];
            char err[128];

            printf("\n--- Login ---\n");
            printf("Username or Email: ");
            readLine(loginId, sizeof(loginId));
            printf("Password: ");
            readLine(password, sizeof(password));

            int status = loginUser(loginId, password, outUser, err, sizeof(err));
            if (status == 1) {
                printf("Welcome back, %s (@%s)!\n", outUser->displayName, outUser->username);
                return 1;
            }
            if (status == -1) {
                printf("%s\n", err);
                if (promptVerifyEmailCli(outUser, loginId, 0))
                    return 1;
                continue;
            }
            printf("Login failed: %s\n", err);
        } else if (choiceStr[0] == '2') {
            char username[MAX_USERNAME_LEN];
            char displayName[MAX_NAME_LEN];
            char email[MAX_EMAIL_LEN];
            char password[64];
            char confirm[64];
            char err[128];
            int sentViaSmtp = 0;

            printf("\n--- Register New Account ---\n");
            printf("Username (3-31 chars, letters/digits/_/-/.): ");
            readLine(username, sizeof(username));
            printf("Display Name (e.g. Sabiar Liku): ");
            readLine(displayName, sizeof(displayName));
            printf("Email Address: ");
            readLine(email, sizeof(email));
            printf("Password (min 4 chars): ");
            readLine(password, sizeof(password));
            printf("Confirm Password: ");
            readLine(confirm, sizeof(confirm));

            if (strcmp(password, confirm) != 0) {
                printf("Registration failed: Passwords do not match.\n");
                continue;
            }

            if (registerUser(username, displayName, email, password,
                             &sentViaSmtp, err, sizeof(err))) {
                printf("Account created! Please verify your email (%s).\n", email);
                if (promptVerifyEmailCli(outUser, username, sentViaSmtp))
                    return 1;
            } else {
                printf("Registration failed: %s\n", err);
            }
        } else if (choiceStr[0] == '3') {
            char loginId[MAX_EMAIL_LEN];
            printf("\nUsername or Email to verify: ");
            readLine(loginId, sizeof(loginId));
            if (promptVerifyEmailCli(outUser, loginId, 0))
                return 1;
        } else if (choiceStr[0] == '4') {
            configureSmtpCli();
        } else {
            printf("Invalid choice. Please enter 0-4.\n");
        }
    }
}

static void showTransactionsCli(const TransactionList *list) {
    printf("\n--- All Transactions (%d entries) ---\n", list->count);
    if (list->count == 0) {
        printf("No transactions recorded yet.\n");
        return;
    }

    printf("%-5s %-12s %-28s %-16s %-14s %-10s\n",
           "ID", "Date", "Description", "Category", "Amount", "Recurring");
    printf("------------------------------------------------------------------------------------\n");

    for (int i = 0; i < list->count; i++) {
        const Transaction *t = &list->items[i];
        char dBuf[16];
        formatDate(t->date, dBuf, sizeof(dBuf));
        printf("%-5d %-12s %-28s %-16s Tk %-11.2f %-10s\n",
               t->id, dBuf, t->description, t->category,
               t->amount, t->isRecurring ? "Yes (Auto)" : "No");
    }
}

static void addTransactionCli(TransactionList *list, HistoryList *history,
                              char categories[][MAX_CAT_LEN], int *catCount) {
    char desc[MAX_DESC_LEN];
    char amtStr[32];
    char catStr[MAX_CAT_LEN];
    char recurStr[16];

    printf("\n--- Add New Transaction ---\n");
    printf("Enter description: ");
    readLine(desc, sizeof(desc));
    if (desc[0] == '\0') {
        printf("Description cannot be empty.\n");
        return;
    }

    printf("Available categories:\n  ");
    for (int i = 0; i < *catCount; i++) {
        printf("%s%s", categories[i], (i < *catCount - 1) ? ", " : "\n");
    }
    printf("Enter category (or type a new one): ");
    readLine(catStr, sizeof(catStr));
    if (catStr[0] == '\0') {
        strncpy(catStr, "Other", sizeof(catStr) - 1);
        catStr[sizeof(catStr) - 1] = '\0';
    }

    printf("Enter amount (Tk): ");
    readLine(amtStr, sizeof(amtStr));
    double amount = atof(amtStr);
    if (amount <= 0.0) {
        printf("Invalid amount. Must be positive.\n");
        return;
    }

    printf("Is this a recurring monthly bill? (y/n): ");
    readLine(recurStr, sizeof(recurStr));
    int isRecurring = (recurStr[0] == 'y' || recurStr[0] == 'Y') ? 1 : 0;

    time_t now = time(NULL);
    if (addTransaction(list, desc, catStr, amount, now, isRecurring)) {
        Transaction *added = &list->items[list->count - 1];
        char details[MAX_DETAIL_LEN];
        snprintf(details, sizeof(details), "Created entry: Tk %.2f in %s",
                 added->amount, added->category);
        recordHistory(history, added->id, "CREATED", added, details);
        addCategory(categories, catCount, catStr);
        saveTransactions(list);
        saveHistory(history);
        printf("Transaction added successfully! (ID: %d)\n", added->id);
    } else {
        printf("Failed to add transaction (memory error).\n");
    }
}

static void editTransactionCli(TransactionList *list, HistoryList *history,
                               char categories[][MAX_CAT_LEN], int *catCount) {
    char idStr[32];
    printf("\n--- Edit Transaction ---\n");
    printf("Enter transaction ID to edit: ");
    readLine(idStr, sizeof(idStr));
    int id = atoi(idStr);

    Transaction *t = findTransaction(list, id);
    if (t == NULL) {
        printf("Transaction with ID %d not found.\n", id);
        return;
    }

    Transaction before = *t;
    char buf[MAX_DESC_LEN];

    printf("Current description [%s] (Enter to keep): ", t->description);
    readLine(buf, sizeof(buf));
    const char *newDesc = (buf[0] != '\0') ? buf : before.description;

    char descCopy[MAX_DESC_LEN];
    strncpy(descCopy, newDesc, sizeof(descCopy) - 1);
    descCopy[sizeof(descCopy) - 1] = '\0';

    char catBuf[MAX_CAT_LEN];
    printf("Current category [%s] (Enter to keep): ", t->category);
    readLine(catBuf, sizeof(catBuf));
    const char *newCat = (catBuf[0] != '\0') ? catBuf : before.category;

    char amtBuf[32];
    printf("Current amount [%.2f] (Enter to keep): ", t->amount);
    readLine(amtBuf, sizeof(amtBuf));
    double newAmt = (amtBuf[0] != '\0') ? atof(amtBuf) : before.amount;
    if (newAmt <= 0.0) {
        printf("Invalid amount. Edit cancelled.\n");
        return;
    }

    char recBuf[16];
    printf("Recurring [%s] (y/n, Enter to keep): ", t->isRecurring ? "y" : "n");
    readLine(recBuf, sizeof(recBuf));
    int newRec = before.isRecurring;
    if (recBuf[0] == 'y' || recBuf[0] == 'Y') newRec = 1;
    else if (recBuf[0] == 'n' || recBuf[0] == 'N') newRec = 0;

    if (updateTransaction(list, id, descCopy, newCat, newAmt, before.date, newRec)) {
        Transaction *after = findTransaction(list, id);
        recordEditHistory(history, &before, after);
        addCategory(categories, catCount, newCat);
        saveTransactions(list);
        saveHistory(history);
        printf("Transaction %d updated and logged to history.\n", id);
    }
}

static void deleteTransactionCli(TransactionList *list, HistoryList *history) {
    char idStr[32];
    printf("\n--- Delete Transaction ---\n");
    printf("Enter transaction ID to delete: ");
    readLine(idStr, sizeof(idStr));
    int id = atoi(idStr);

    Transaction *t = findTransaction(list, id);
    if (t == NULL) {
        printf("Transaction with ID %d not found.\n", id);
        return;
    }

    printf("Deleting '%s' (Tk %.2f). Confirm? (y/n): ", t->description, t->amount);
    char conf[16];
    readLine(conf, sizeof(conf));
    if (conf[0] == 'y' || conf[0] == 'Y') {
        char details[MAX_DETAIL_LEN];
        snprintf(details, sizeof(details), "Deleted entry '%s' (Tk %.2f, %s)",
                 t->description, t->amount, t->category);
        recordHistory(history, id, "DELETED", t, details);
        deleteTransaction(list, id);
        saveTransactions(list);
        saveHistory(history);
        printf("Transaction %d deleted.\n", id);
    } else {
        printf("Deletion canceled.\n");
    }
}

static void showHistoryCli(const HistoryList *history) {
    char idStr[32];
    printf("\n--- Entry Change History ---\n");
    printf("Enter Transaction ID (or 0 / 'all' for full history): ");
    readLine(idStr, sizeof(idStr));

    int filterId = (idStr[0] == '\0' || strcmp(idStr, "all") == 0) ? 0 : atoi(idStr);

    printf("\n%-5s %-20s %-10s %-12s %-14s %s\n",
           "ID", "Timestamp", "Action", "Amount", "Category", "Details");
    printf("------------------------------------------------------------------------------------------\n");

    int shown = 0;
    for (int i = 0; i < history->count; i++) {
        const HistoryEntry *e = &history->items[i];
        if (filterId > 0 && e->txId != filterId) continue;

        char dtBuf[24];
        formatDateTime(e->timestamp, dtBuf, sizeof(dtBuf));
        printf("%-5d %-20s %-10s Tk %-9.2f %-14s %s\n",
               e->txId, dtBuf, e->action, e->amount, e->category, e->details);
        shown++;
    }
    if (shown == 0) {
        printf("No history records found%s.\n", filterId > 0 ? " for that entry ID" : "");
    }
}

static void showBudgetStatusCli(const TransactionList *txns, const BudgetList *budgets) {
    printf("\n--- Monthly Budget Status ---\n");
    if (budgets->count == 0) {
        printf("No monthly budgets set. Choose option 7 to set category limits.\n");
        return;
    }

    printf("%-18s %-16s %-16s %-12s %s\n",
           "Category", "Spent This Month", "Monthly Limit", "Usage", "Status");
    printf("--------------------------------------------------------------------------\n");

    for (int i = 0; i < budgets->count; i++) {
        const char *cat   = budgets->items[i].category;
        double      limit = budgets->items[i].limit;
        double      spent = spentThisMonthByCategory(txns, cat);
        double      pct   = (limit > 0.0) ? (spent / limit * 100.0) : 0.0;
        double      diff  = limit - spent;

        char bar[16];
        int filled = (int)(pct / 10.0);
        if (filled > 10) filled = 10;
        for (int b = 0; b < 10; b++) {
            bar[b] = (b < filled) ? '=' : '-';
        }
        bar[10] = '\0';

        char status[32];
        if (diff < 0.0)
            snprintf(status, sizeof(status), "OVER by Tk %.0f!", -diff);
        else
            snprintf(status, sizeof(status), "Tk %.0f left", diff);

        printf("%-18s Tk %-13.2f Tk %-13.2f [%s] %3.0f%%  %s\n",
               cat, spent, limit, bar, pct, status);
    }
}

static void setBudgetCli(BudgetList *budgets, char categories[][MAX_CAT_LEN], int count) {
    char catStr[MAX_CAT_LEN];
    char limStr[32];

    printf("\n--- Set Category Monthly Budget ---\n");
    printf("Available categories:\n  ");
    for (int i = 0; i < count; i++) {
        printf("%s%s", categories[i], (i < count - 1) ? ", " : "\n");
    }
    printf("Enter category name: ");
    readLine(catStr, sizeof(catStr));

    printf("Enter monthly spending limit (Tk): ");
    readLine(limStr, sizeof(limStr));
    double limit = atof(limStr);
    if (limit <= 0.0) {
        printf("Invalid limit. Must be greater than 0.\n");
        return;
    }

    setBudget(budgets, catStr, limit);
    saveBudgets(budgets);
    printf("Budget limit of Tk %.2f set for '%s'.\n", limit, catStr);
}

static void showInsightsCli(const TransactionList *list) {
    printf("\n--- Financial Insights & Analytics ---\n");
    printf("Total Lifetime Spending:    Tk %.2f\n", totalSpent(list));
    printf("Spent This Calendar Month:  Tk %.2f\n", spentThisMonth(list));
    printf("Top Spending Category:      %s\n", topCategory(list));
    printf("Total Recorded Entries:     %d\n", list->count);

    time_t now = time(NULL);
    struct tm *tmNow = localtime(&now);
    int curYear = tmNow ? (tmNow->tm_year + 1900) : 2026;
    double totals[12];
    monthlyTotals(list, totals, curYear);

    static const char *mNames[12] = {
        "Jan","Feb","Mar","Apr","May","Jun",
        "Jul","Aug","Sep","Oct","Nov","Dec"
    };

    printf("\nMonthly Breakdown (%d):\n", curYear);
    for (int m = 0; m < 12; m++) {
        if (totals[m] > 0.0) {
            printf("  %-4s: Tk %10.2f\n", mNames[m], totals[m]);
        }
    }
}

static void showForecastCli(const TransactionList *list) {
    double nextMonth = forecastNextMonth(list);
    printf("\n--- Expenditure Forecasting (Linear Regression) ---\n");
    printf("Based on your past 6-month spending slope:\n");
    printf("  - Projected Spending Next Month:  Tk %.2f\n", nextMonth);
    printf("  - 3-Month Estimated Outflow:      Tk %.2f\n", nextMonth * 3.0);
    printf("  - Projected 12-Month Run-Rate:    Tk %.2f\n", nextMonth * 12.0);
}

static void runWhatIfSimulatorCli(const TransactionList *list, char categories[][MAX_CAT_LEN], int count) {
    char catStr[MAX_CAT_LEN];
    char cutStr[32];

    printf("\n--- Interactive 'What-If' Savings Simulator ---\n");
    printf("Test lifestyle changes to project your annual cash savings.\n");
    printf("Available categories:\n  ");
    for (int i = 0; i < count; i++) {
        printf("%s%s", categories[i], (i < count - 1) ? ", " : "\n");
    }
    printf("Select category to trim: ");
    readLine(catStr, sizeof(catStr));

    printf("Enter cut percentage (e.g. 10, 20, 30): ");
    readLine(cutStr, sizeof(cutStr));
    double cut = atof(cutStr);
    if (cut <= 0.0) cut = 20.0;

    double annualSavings = whatIfSavings(list, catStr, cut);
    double monthlySavings = annualSavings / 12.0;

    printf("\n=======================================================\n");
    printf(" SCENARIO: Cut '%s' spending by %.0f%%\n", catStr, cut);
    printf(" - Monthly Cash Saved:   + Tk %.2f / month\n", monthlySavings);
    printf(" - Annual Cash Retained: + Tk %.2f / year\n", annualSavings);
    printf("=======================================================\n");
}

static void exportDataCli(const TransactionList *txns, const BudgetList *budgets) {
    system("if not exist exports mkdir exports 2>nul");
    int csvOk = exportCSV(txns, "exports/transactions.csv");
    int rptOk = exportReport(txns, budgets, "exports/report.txt");

    printf("\n--- Exporting Financial Data ---\n");
    if (csvOk) printf("Transactions exported to exports/transactions.csv\n");
    else       printf("Failed to write exports/transactions.csv\n");

    if (rptOk) printf("Audit report generated at exports/report.txt\n");
    else       printf("Failed to write exports/report.txt\n");
}

int runCliMenu(const User *user, TransactionList *list, BudgetList *budgets,
               HistoryList *history, char categories[][MAX_CAT_LEN],
               int *catCount) {
    char choiceStr[32];

    while (1) {
        printf("\n=====================================================\n");
        printf("  SmartSpend — Terminal Expense Tracker (@%s)\n",
               (user && user->username[0]) ? user->username : "guest");
        printf("=====================================================\n");
        printf("  [1]  View All Transactions (Table View)\n");
        printf("  [2]  Add New Transaction\n");
        printf("  [3]  Edit Transaction (by ID)\n");
        printf("  [4]  Delete Transaction (by ID)\n");
        printf("  [5]  View History for Each Entry\n");
        printf("  [6]  Budget Tracker & Limit Alerts\n");
        printf("  [7]  Set Monthly Category Budget\n");
        printf("  [8]  Financial Insights & Analytics\n");
        printf("  [9]  Linear Regression Forecast (Next Month)\n");
        printf("  [10] 'What-If' Lifestyle Savings Simulator\n");
        printf("  [11] Export Data (CSV & Audit Report)\n");
        printf("  [12] Logout / Switch Account\n");
        printf("  [0]  Save & Exit\n");
        printf("=====================================================\n");
        printf("Enter your choice [0-12]: ");
        readLine(choiceStr, sizeof(choiceStr));

        int choice = atoi(choiceStr);
        if (choiceStr[0] < '0' || choiceStr[0] > '9') choice = -1;

        switch (choice) {
        case 1:  showTransactionsCli(list); break;
        case 2:  addTransactionCli(list, history, categories, catCount); break;
        case 3:  editTransactionCli(list, history, categories, catCount); break;
        case 4:  deleteTransactionCli(list, history); break;
        case 5:  showHistoryCli(history); break;
        case 6:  showBudgetStatusCli(list, budgets); break;
        case 7:  setBudgetCli(budgets, categories, *catCount); break;
        case 8:  showInsightsCli(list); break;
        case 9:  showForecastCli(list); break;
        case 10: runWhatIfSimulatorCli(list, categories, *catCount); break;
        case 11: exportDataCli(list, budgets); break;
        case 12:
            saveTransactions(list);
            saveBudgets(budgets);
            saveHistory(history);
            printf("\nLogged out of @%s.\n",
                   (user && user->username[0]) ? user->username : "guest");
            return 1;
        case 0:
            saveTransactions(list);
            saveBudgets(budgets);
            saveHistory(history);
            printf("\nData saved. Goodbye!\n");
            return 0;
        default:
            printf("Invalid selection. Please choose a number from 0 to 12.\n");
            break;
        }
    }
}
