#include "storage.h"
#include "transaction.h"
#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENCRYPTED_HEADER "SSDP1"
#define HEADER_LEN 5
#define MAX_FILE_SIZE (16 * 1024 * 1024)

static char *duplicateString(const char *source) {
    size_t length = strlen(source) + 1;
    char *copy = (char *)malloc(length);
    if (copy) memcpy(copy, source, length);
    return copy;
}

static int ensureDataDir(void) {
    if (CreateDirectoryA("data", NULL)) return 1;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

static int readBytes(const char *path, BYTE **data, DWORD *size) {
    FILE *f = fopen(path, "rb");
    long n;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) || (n = ftell(f)) < 0 ||
        n > MAX_FILE_SIZE || fseek(f, 0, SEEK_SET)) {
        fclose(f); return 0;
    }
    *data = (BYTE *)malloc((size_t)n + 1);
    if (!*data) { fclose(f); return 0; }
    if (fread(*data, 1, (size_t)n, f) != (size_t)n) {
        free(*data); *data = NULL; fclose(f); return 0;
    }
    (*data)[n] = 0;
    *size = (DWORD)n;
    fclose(f);
    return 1;
}

static int decryptBytes(const BYTE *raw, DWORD rawSize,
                        BYTE **plain, DWORD *plainSize) {
    DATA_BLOB input, output;
    if (rawSize <= HEADER_LEN ||
        memcmp(raw, ENCRYPTED_HEADER, HEADER_LEN) != 0) return 0;
    input.pbData = (BYTE *)(raw + HEADER_LEN);
    input.cbData = rawSize - HEADER_LEN;
    if (!CryptUnprotectData(&input, NULL, NULL, NULL, NULL,
                            CRYPTPROTECT_UI_FORBIDDEN, &output)) return 0;
    *plain = (BYTE *)malloc((size_t)output.cbData + 1);
    if (!*plain) { LocalFree(output.pbData); return 0; }
    memcpy(*plain, output.pbData, output.cbData);
    (*plain)[output.cbData] = 0;
    *plainSize = output.cbData;
    LocalFree(output.pbData);
    return 1;
}

static int writeEncrypted(const char *path, const char *plain, DWORD size) {
    DATA_BLOB input, output;
    char temp[MAX_PATH];
    FILE *f;
    int ok = 0;
    if (!ensureDataDir()) return 0;
    input.pbData = (BYTE *)plain;
    input.cbData = size;
    if (!CryptProtectData(&input, L"SmartSpend finance data", NULL, NULL,
                          NULL, CRYPTPROTECT_UI_FORBIDDEN, &output)) return 0;
    int tempLength = snprintf(temp, sizeof(temp), "%s.tmp", path);
    if (tempLength < 0 || (size_t)tempLength >= sizeof(temp)) {
        LocalFree(output.pbData); return 0;
    }
    f = fopen(temp, "wb");
    if (f) {
        ok = fwrite(ENCRYPTED_HEADER, 1, HEADER_LEN, f) == HEADER_LEN &&
             fwrite(output.pbData, 1, output.cbData, f) == output.cbData;
        if (fclose(f) != 0) ok = 0;
    }
    if (ok)
        ok = MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING |
                                     MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileA(temp);
    LocalFree(output.pbData);
    return ok;
}

static int parseTransactions(TransactionList *list, const char *contents) {
    char *copy = duplicateString(contents), *line;
    int maxId = 0;
    if (!copy) return 0;
    line = strtok_s(copy, "\n", &ctx);
    while (line) {
        int id, recurring, commas = 0;
        double amount;
        long long date;
        char desc[MAX_DESC_LEN] = {0}, cat[MAX_CAT_LEN] = {0};
        char *catStart = NULL, *descStart = NULL, *p;
        if (sscanf(line, "%d,%lld,%lf,%d,", &id, &date, &amount,
                   &recurring) == 4) {
            for (p = line; *p; ++p) if (*p == ',') {
                ++commas;
                if (commas == 4) catStart = p + 1;
                if (commas == 5) { descStart = p + 1; break; }
            }
            if (catStart && id > 0 && amount >= 0.0) {
                if (descStart) {
                    size_t len = (size_t)(descStart - catStart - 1);
                    if (len >= MAX_CAT_LEN) len = MAX_CAT_LEN - 1;
                    memcpy(cat, catStart, len);
                    strncpy(desc, descStart, MAX_DESC_LEN - 1);
                    desc[strcspn(desc, "\r")] = 0;
                } else {
                    strncpy(cat, catStart, MAX_CAT_LEN - 1);
                    cat[strcspn(cat, "\r")] = 0;
                }
                if (addTransaction(list, desc, cat, amount,
                                   (time_t)date, recurring)) {
                    list->items[list->count - 1].id = id;
                    if (id > maxId) maxId = id;
                }
            }
        }
        line = strtok_s(NULL, "\n", &ctx);
    }
    free(copy);
    setNextId(maxId + 1);
    return 1;
}

static int parseBudgets(BudgetList *list, const char *contents) {
    char *copy = _strdup(contents), *line, *ctx = NULL;
    if (!copy) return 0;
    list->count = 0;
    line = strtok_s(copy, "\n", &ctx);
    while (line && list->count < MAX_CATEGORIES) {
        char cat[MAX_CAT_LEN] = {0};
        double limit;
        if (sscanf(line, "%31[^,],%lf", cat, &limit) == 2 && limit >= 0.0) {
            strncpy(list->items[list->count].category, cat, MAX_CAT_LEN - 1);
            list->items[list->count].category[MAX_CAT_LEN - 1] = 0;
            list->items[list->count].limit = limit;
            ++list->count;
        }
        line = strtok_s(NULL, "\n", &ctx);
    }
    free(copy);
    return 1;
}

int loadTransactions(TransactionList *list) {
    BYTE *raw = NULL, *plain = NULL;
    DWORD rawSize = 0, plainSize = 0;
    int encrypted, ok;
    if (!readBytes(DATA_FILE, &raw, &rawSize)) return 0;
    encrypted = rawSize >= HEADER_LEN &&
                memcmp(raw, ENCRYPTED_HEADER, HEADER_LEN) == 0;
    if (encrypted) {
        ok = decryptBytes(raw, rawSize, &plain, &plainSize);
        free(raw);
        if (!ok) return 0;
    } else { plain = raw; plainSize = rawSize; }
    ok = parseTransactions(list, (char *)plain);
    free(plain);
    if (ok && !encrypted) ok = saveTransactions(list);
    (void)plainSize;
    return ok;
}

int saveTransactions(const TransactionList *list) {
    size_t cap = (size_t)list->count * 320 + 1, used = 0;
    char *buf = (char *)malloc(cap);
    int i, ok;
    if (!buf) return 0;
    buf[0] = 0;
    for (i = 0; i < list->count; ++i) {
        const Transaction *t = &list->items[i];
        int n = snprintf(buf + used, cap - used, "%d,%lld,%.2f,%d,%s,%s\n",
                         t->id, (long long)t->date, t->amount,
                         t->isRecurring, t->category, t->description);
        if (n < 0 || (size_t)n >= cap - used) { free(buf); return 0; }
        used += (size_t)n;
    }
    ok = writeEncrypted(DATA_FILE, buf, (DWORD)used);
    free(buf);
    return ok;
}

int loadBudgets(BudgetList *list) {
    BYTE *raw = NULL, *plain = NULL;
    DWORD rawSize = 0, plainSize = 0;
    int encrypted, ok;
    if (!readBytes(BUDGET_FILE, &raw, &rawSize)) {
        list->count = 0; return 0;
    }
    encrypted = rawSize >= HEADER_LEN &&
                memcmp(raw, ENCRYPTED_HEADER, HEADER_LEN) == 0;
    if (encrypted) {
        ok = decryptBytes(raw, rawSize, &plain, &plainSize);
        free(raw);
        if (!ok) return 0;
    } else { plain = raw; plainSize = rawSize; }
    ok = parseBudgets(list, (char *)plain);
    free(plain);
    if (ok && !encrypted) ok = saveBudgets(list);
    (void)plainSize;
    return ok;
}

int saveBudgets(const BudgetList *list) {
    size_t cap = (size_t)list->count * 64 + 1, used = 0;
    char *buf = (char *)malloc(cap);
    int i, ok;
    if (!buf) return 0;
    buf[0] = 0;
    for (i = 0; i < list->count; ++i) {
        int n = snprintf(buf + used, cap - used, "%s,%.2f\n",
                         list->items[i].category, list->items[i].limit);
        if (n < 0 || (size_t)n >= cap - used) { free(buf); return 0; }
        used += (size_t)n;
    }
    ok = writeEncrypted(BUDGET_FILE, buf, (DWORD)used);
    free(buf);
    return ok;
}
