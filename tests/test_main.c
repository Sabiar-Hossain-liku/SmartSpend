#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <time.h>

#include "../src/core/common.h"
#include "../src/core/auth.h"
#include "../src/core/secure_storage.h"
#include "../src/core/transaction.h"
#include "../src/core/category.h"
#include "../src/core/insights.h"
#include "../src/core/budget.h"
#include "../src/core/storage.h"
#include "../src/core/history.h"
#include "../src/core/export.h"

static int g_tests_run = 0;
static int g_tests_passed = 0;

#define RUN_TEST(fn) do { \
    printf("Running %s... ", #fn); \
    g_tests_run++; \
    fn(); \
    g_tests_passed++; \
    printf("PASS\n"); \
} while(0)

/* Return 1 if the binary file at path contains the given text substring. */
static int fileContainsText(const char *path, const char *text) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) return 0;
    fseek(file, 0, SEEK_END);
    long fileLen = ftell(file);
    if (fileLen < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return 0;
    }

    size_t textLen = strlen(text);
    unsigned char *contents = (unsigned char *)malloc((size_t)fileLen);
    if (contents == NULL && fileLen > 0) {
        fclose(file);
        return 0;
    }
    size_t readLen = fread(contents, 1, (size_t)fileLen, file);
    fclose(file);
    int found = 0;
    for (size_t i = 0; i + textLen <= readLen; i++) {
        if (memcmp(contents + i, text, textLen) == 0) {
            found = 1;
            break;
        }
    }
    free(contents);
    return found;
}

/* Verify DPAPI encryption/decryption and plaintext migration in secure_storage. */
void test_secure_storage_and_legacy_migration(void) {
    const char *path = "tests_output/test_secure_migration.dat";
    system("if not exist tests_output mkdir tests_output 2>nul");
    remove(path);

    FILE *legacy = fopen(path, "wb");
    assert(legacy != NULL);
    const char *legacyData = "legacy transaction data\n";
    assert(fwrite(legacyData, 1, strlen(legacyData), legacy) == strlen(legacyData));
    fclose(legacy);

    char *contents;
    size_t length;
    assert(readSecureFile(path, &contents, &length) == SECURE_FILE_OK);
    assert(length == strlen(legacyData));
    assert(strcmp(contents, legacyData) == 0);
    free(contents);
    assert(fileContainsText(path, legacyData) == 0);

    assert(writeSecureFile(path, "new protected data", 18) == SECURE_FILE_OK);
    assert(readSecureFile(path, &contents, &length) == SECURE_FILE_OK);
    assert(length == 18);
    assert(strcmp(contents, "new protected data") == 0);
    free(contents);
    remove(path);
}

/* Verify date/time formatting and month comparison helpers. */
void test_common_date_utils(void) {
    char buf[32];
    char dtBuf[32];
    time_t now = time(NULL);
    formatDate(now, buf, sizeof(buf));
    assert(strlen(buf) == 10);
    assert(buf[2] == '/' && buf[5] == '/');

    formatDateTime(now, dtBuf, sizeof(dtBuf));
    assert(strlen(dtBuf) == 19);
    assert(dtBuf[10] == ' ' && dtBuf[13] == ':' && dtBuf[16] == ':');

    struct tm tm_sample = {0};
    tm_sample.tm_year = 126; /* 2026 */
    tm_sample.tm_mon  = 10;  /* Nov */
    tm_sample.tm_mday = 17;
    time_t t1 = mktime(&tm_sample);

    tm_sample.tm_mday = 20;
    time_t t2 = mktime(&tm_sample);
    assert(sameMonth(t1, t2) == 1);
    assert(inMonth(t1, 10, 126) == 1);
    assert(inMonth(t1, 9, 126) == 0);

    tm_sample.tm_mon = 11; /* Dec */
    time_t t3 = mktime(&tm_sample);
    assert(sameMonth(t1, t3) == 0);
}

/* Verify adding, finding, updating, and deleting transactions. */
void test_transaction_crud(void) {
    TransactionList list;
    initList(&list);
    assert(list.count == 0);
    assert(list.capacity >= INITIAL_CAP);

    time_t now = time(NULL);
    int ok = addTransaction(&list, "Coffee", "Food", 150.0, now, 0);
    assert(ok == 1);
    assert(list.count == 1);
    assert(strcmp(list.items[0].description, "Coffee") == 0);
    assert(strcmp(list.items[0].category, "Food") == 0);
    assert(list.items[0].amount == 150.0);

    int id1 = list.items[0].id;
    Transaction *found = findTransaction(&list, id1);
    assert(found != NULL);
    assert(strcmp(found->description, "Coffee") == 0);

    /* Test updateTransaction */
    assert(updateTransaction(&list, id1, "Iced Coffee", "Food", 180.0, now, 0) == 1);
    assert(strcmp(found->description, "Iced Coffee") == 0);
    assert(found->amount == 180.0);

    addTransaction(&list, "Metro", "Transport", 80.0, now, 1);
    assert(list.count == 2);
    int id2 = list.items[1].id;

    assert(deleteTransaction(&list, id1) == 1);
    assert(list.count == 1);
    assert(findTransaction(&list, id1) == NULL);
    assert(findTransaction(&list, id2) != NULL);

    freeList(&list);
    assert(list.items == NULL);
    assert(list.count == 0);
}

/* Verify category initialization, lookup, insertion, and collection. */
void test_category_operations(void) {
    char cats[MAX_CATEGORIES][MAX_CAT_LEN];
    int count = 0;

    initCategories(cats, &count);
    assert(count > 0);
    assert(findCategory(cats, count, "Food") >= 0);
    assert(findCategory(cats, count, "NonExistentCat") == -1);

    int prevCount = count;
    addCategory(cats, &count, "CustomCat");
    assert(count == prevCount + 1);
    assert(findCategory(cats, count, "CustomCat") >= 0);

    /* duplicate add should not increment */
    addCategory(cats, &count, "CustomCat");
    assert(count == prevCount + 1);
}

/* Verify total spending, top category, What-If savings, and recurring bills. */
void test_insights_and_whatif(void) {
    TransactionList list;
    initList(&list);
    time_t now = time(NULL);

    addTransaction(&list, "Meal 1", "Food", 500.0, now, 0);
    addTransaction(&list, "Meal 2", "Food", 300.0, now, 0);
    addTransaction(&list, "Bus", "Transport", 200.0, now, 1);

    assert(totalSpent(&list) == 1000.0);
    assert(spentThisMonth(&list) == 1000.0);
    assert(spentByCategory(&list, "Food") == 800.0);
    assert(spentByCategory(&list, "Transport") == 200.0);
    assert(strcmp(topCategory(&list), "Food") == 0);

    double savings = whatIfSavings(&list, "Food", 20.0);
    assert(savings > 0.0);

    /* Test recurring expansion */
    int beforeCount = list.count;
    applyRecurring(&list);
    /* already in this month, should not duplicate */
    assert(list.count == beforeCount);

    /* Add a recurring transaction from last month */
    time_t lastMonth = now - (40 * 86400);
    addTransaction(&list, "Internet", "Utilities", 700.0, lastMonth, 1);
    beforeCount = list.count;
    applyRecurring(&list);
    /* Should add an entry for this month */
    assert(list.count == beforeCount + 1);
    assert(strcmp(list.items[list.count - 1].description, "Internet") == 0);
    assert(sameMonth(list.items[list.count - 1].date, now) == 1);

    freeList(&list);
}

/* Verify setting budget limits and detecting over-budget spending. */
void test_budget_operations(void) {
    BudgetList budgets;
    budgets.count = 0;

    TransactionList txns;
    initList(&txns);
    time_t now = time(NULL);

    addTransaction(&txns, "Groceries", "Food", 4500.0, now, 0);
    setBudget(&budgets, "Food", 4000.0);

    assert(getBudgetLimit(&budgets, "Food") == 4000.0);
    assert(isOverBudget(&budgets, &txns, "Food") == 1);

    setBudget(&budgets, "Food", 5000.0);
    assert(isOverBudget(&budgets, &txns, "Food") == 0);

    freeList(&txns);
}

/* Verify CSV and plaintext report generation. */
void test_export_operations(void) {
    TransactionList txns;
    initList(&txns);
    BudgetList budgets;
    budgets.count = 0;
    time_t now = time(NULL);

    addTransaction(&txns, "Book", "Education", 250.0, now, 0);
    setBudget(&budgets, "Education", 500.0);

    system("if not exist tests_output mkdir tests_output 2>nul");
    int csvOk = exportCSV(&txns, "tests_output/test.csv");
    assert(csvOk == 1);
    assert(fileContainsText("tests_output/test.csv", "ID,Date") == 1);

    int rptOk = exportReport(&txns, &budgets, "tests_output/test_report.txt");
    assert(rptOk == 1);
    assert(fileContainsText("tests_output/test_report.txt",
                            "SmartSpend Financial Report") == 1);

    freeList(&txns);
}

/* Verify username validation, registration, duplicate checks, and login. */
void test_auth_registration_and_login(void) {
    system("if not exist tests_output mkdir tests_output 2>nul");
    remove("tests_output/test_users.dat");
    setUsersFile("tests_output/test_users.dat");

    char err[128];
    User loggedIn;

    assert(isValidUsername("liku_01") == 1);
    assert(isValidUsername("ab") == 0);
    assert(isValidUsername("bad user!") == 0);

    /* Short password rejected */
    assert(registerUser("liku", "Sabiar Liku", "123", err, sizeof(err)) == 0);

    /* Valid registration */
    assert(registerUser("liku", "Sabiar Liku", "secret123", err, sizeof(err)) == 1);
    assert(fileContainsText("tests_output/test_users.dat", "Sabiar Liku") == 0);
    assert(userExists("liku") == 1);
    assert(countUsers() == 1);

    /* Duplicate registration rejected */
    assert(registerUser("liku", "Another", "pass999", err, sizeof(err)) == 0);

    /* Wrong password fails, right password succeeds */
    assert(loginUser("liku", "wrongpass", &loggedIn, err, sizeof(err)) == 0);
    assert(loginUser("liku", "secret123", &loggedIn, err, sizeof(err)) == 1);
    assert(strcmp(loggedIn.username, "liku") == 0);
    assert(strcmp(loggedIn.displayName, "Sabiar Liku") == 0);

    setUsersFile(NULL);
}

/* Verify history recording, edit diffs, backfilling, and per-user persistence. */
void test_entry_history_and_persistence(void) {
    TransactionList txns;
    HistoryList hist;
    initList(&txns);
    initHistory(&hist);

    time_t now = time(NULL);
    addTransaction(&txns, "Lunch", "Food", 250.0, now, 0);
    Transaction *t = &txns.items[0];
    int id = t->id;

    assert(recordHistory(&hist, id, "CREATED", t, "Created entry") == 1);

    Transaction before = *t;
    updateTransaction(&txns, id, "Team Lunch", "Entertainment", 450.0, now, 0);
    assert(recordEditHistory(&hist, &before, t) == 1);

    HistoryEntry out[10];
    int n = getEntryHistory(&hist, id, out, 10);
    assert(n == 2);
    assert(strcmp(out[0].action, "CREATED") == 0);
    assert(strcmp(out[1].action, "EDITED") == 0);
    assert(strstr(out[1].details, "250.00 -> Tk 450.00") != NULL);

    /* Test backfill for an entry with no history */
    addTransaction(&txns, "Bus Ticket", "Transport", 60.0, now, 0);
    int id2 = txns.items[1].id;
    backfillHistory(&hist, &txns);
    assert(getEntryHistory(&hist, id2, out, 10) == 1);

    /* Test save & reload per-user history */
    setStorageUser("testuser_hist");
    assert(saveHistory(&hist) == 1);
    assert(fileContainsText("data/u_testuser_hist_history.dat", "Lunch") == 0);

    HistoryList reloaded;
    initHistory(&reloaded);
    assert(loadHistory(&reloaded) == 1);
    assert(reloaded.count == hist.count);
    assert(getEntryHistory(&reloaded, id, out, 10) == 2);

    setStorageUser(NULL);
    remove("data/u_testuser_hist_history.dat");
    freeList(&txns);
    freeHistory(&hist);
    freeHistory(&reloaded);
}

/* Run all SmartSpend unit tests and return 0 if every test passes. */
int main(void) {
    printf("=== SmartSpend Unit Tests ===\n");
    RUN_TEST(test_common_date_utils);
    RUN_TEST(test_transaction_crud);
    RUN_TEST(test_category_operations);
    RUN_TEST(test_insights_and_whatif);
    RUN_TEST(test_budget_operations);
    RUN_TEST(test_export_operations);
    RUN_TEST(test_secure_storage_and_legacy_migration);
    RUN_TEST(test_auth_registration_and_login);
    RUN_TEST(test_entry_history_and_persistence);

    printf("=============================\n");
    printf("Summary: %d / %d tests passed successfully.\n", g_tests_passed, g_tests_run);
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
