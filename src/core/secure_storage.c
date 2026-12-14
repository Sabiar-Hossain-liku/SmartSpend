#include "secure_storage.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const BYTE FILE_MAGIC[] = {'S', 'S', 'D', 'P', 'A', 'P', 'I', '1'};
static const BYTE LEGACY_MAGIC[] = {'S', 'S', 'D', 'P', '1'};

/* Display a one-time Windows error dialog if protected storage fails. */
static void showStorageError(const char *path) {
    static int alreadyShown;
    if (alreadyShown) return;
    alreadyShown = 1;

    char message[640];
    snprintf(message, sizeof(message),
             "SmartSpend could not read, decrypt, or save protected data at:\n%s\n\n"
             "Use the same Windows account that protected this data and check "
             "that the file is accessible. The original data was not replaced.",
             path);
    MessageBoxA(NULL, message, "SmartSpend Secure Storage Error",
                MB_OK | MB_ICONERROR);
}

/* Encrypt data with Windows DPAPI and atomically write it to path. */
int writeSecureFile(const char *path, const char *data, size_t length) {
    if (path == NULL || (data == NULL && length > 0) || length > MAXDWORD) {
        if (path != NULL) showStorageError(path);
        return SECURE_FILE_ERROR;
    }

    BYTE empty = 0;
    DATA_BLOB input;
    input.pbData = (BYTE *)(length > 0 ? data : (const char *)&empty);
    input.cbData = (DWORD)length;

    DATA_BLOB encrypted = {0};
    if (!CryptProtectData(&input, L"SmartSpend data", NULL, NULL, NULL,
                          CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) {
        showStorageError(path);
        return SECURE_FILE_ERROR;
    }

    size_t tempLength = strlen(path) + sizeof(".tmp");
    char *tempPath = (char *)malloc(tempLength);
    if (tempPath == NULL) {
        LocalFree(encrypted.pbData);
        showStorageError(path);
        return SECURE_FILE_ERROR;
    }
    snprintf(tempPath, tempLength, "%s.tmp", path);

    FILE *file = fopen(tempPath, "wb");
    if (file == NULL) {
        LocalFree(encrypted.pbData);
        free(tempPath);
        showStorageError(path);
        return SECURE_FILE_ERROR;
    }

    int ok = fwrite(FILE_MAGIC, 1, sizeof(FILE_MAGIC), file) == sizeof(FILE_MAGIC)
          && fwrite(encrypted.pbData, 1, encrypted.cbData, file) == encrypted.cbData
          && fflush(file) == 0;
    if (fclose(file) != 0) ok = 0;

    if (ok && !MoveFileExA(tempPath, path,
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        ok = 0;
    if (!ok) {
        DeleteFileA(tempPath);
        showStorageError(path);
    }

    LocalFree(encrypted.pbData);
    free(tempPath);
    return ok ? SECURE_FILE_OK : SECURE_FILE_ERROR;
}

/* Decrypt a DPAPI ciphertext blob into a newly allocated null-terminated buffer. */
static int decryptBlob(const BYTE *cipher, DWORD cipherLen,
                       const char *path, char **data, size_t *length) {
    DATA_BLOB encrypted;
    encrypted.pbData = (BYTE *)cipher;
    encrypted.cbData = cipherLen;
    DATA_BLOB decrypted = {0};
    if (!CryptUnprotectData(&encrypted, NULL, NULL, NULL, NULL,
                            CRYPTPROTECT_UI_FORBIDDEN, &decrypted)) {
        showStorageError(path);
        return 0;
    }

    char *plain = (char *)malloc((size_t)decrypted.cbData + 1);
    if (plain == NULL) {
        LocalFree(decrypted.pbData);
        showStorageError(path);
        return 0;
    }
    memcpy(plain, decrypted.pbData, decrypted.cbData);
    plain[decrypted.cbData] = '\0';
    *data = plain;
    *length = decrypted.cbData;
    LocalFree(decrypted.pbData);
    return 1;
}

/* Read and decrypt a DPAPI file, migrating legacy or plaintext files if needed. */
int readSecureFile(const char *path, char **data, size_t *length) {
    if (path == NULL || data == NULL || length == NULL)
        return SECURE_FILE_ERROR;
    *data = NULL;
    *length = 0;

    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        if (errno == ENOENT) return SECURE_FILE_MISSING;
        showStorageError(path);
        return SECURE_FILE_ERROR;
    }

    int ok = fseek(file, 0, SEEK_END) == 0;
    long fileSize = ok ? ftell(file) : -1;
    if (fileSize < 0 || (unsigned long)fileSize > MAXDWORD ||
        fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        showStorageError(path);
        return SECURE_FILE_ERROR;
    }

    BYTE *raw = (BYTE *)malloc((size_t)fileSize + 1);
    if (raw == NULL) {
        fclose(file);
        showStorageError(path);
        return SECURE_FILE_ERROR;
    }
    if (fread(raw, 1, (size_t)fileSize, file) != (size_t)fileSize) {
        free(raw);
        fclose(file);
        showStorageError(path);
        return SECURE_FILE_ERROR;
    }
    fclose(file);
    raw[fileSize] = '\0';

    if ((size_t)fileSize >= sizeof(FILE_MAGIC) &&
        memcmp(raw, FILE_MAGIC, sizeof(FILE_MAGIC)) == 0) {
        int decryptedOk = decryptBlob(raw + sizeof(FILE_MAGIC),
                                      (DWORD)((size_t)fileSize - sizeof(FILE_MAGIC)),
                                      path, data, length);
        free(raw);
        return decryptedOk ? SECURE_FILE_OK : SECURE_FILE_ERROR;
    }

    if ((size_t)fileSize >= sizeof(LEGACY_MAGIC) &&
        memcmp(raw, LEGACY_MAGIC, sizeof(LEGACY_MAGIC)) == 0) {
        char *plain = NULL;
        size_t plainLen = 0;
        int decryptedOk = decryptBlob(raw + sizeof(LEGACY_MAGIC),
                                      (DWORD)((size_t)fileSize - sizeof(LEGACY_MAGIC)),
                                      path, &plain, &plainLen);
        free(raw);
        if (!decryptedOk) return SECURE_FILE_ERROR;
        if (writeSecureFile(path, plain, plainLen) != SECURE_FILE_OK) {
            free(plain);
            return SECURE_FILE_ERROR;
        }
        *data = plain;
        *length = plainLen;
        return SECURE_FILE_OK;
    }

    if (writeSecureFile(path, (const char *)raw, (size_t)fileSize)
        != SECURE_FILE_OK) {
        free(raw);
        return SECURE_FILE_ERROR;
    }

    *data = (char *)raw;
    *length = (size_t)fileSize;
    return SECURE_FILE_OK;
}

/* Scan data\*.dat and upgrade any unencrypted or legacy files in place. */
int migrateDataDirectory(void) {
    WIN32_FIND_DATAA entry;
    HANDLE search = FindFirstFileA("data\\*.dat", &entry);
    if (search == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return 1;
        showStorageError("data\\*.dat");
        return 0;
    }

    int ok = 1;
    do {
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;

        char path[MAX_PATH];
        int pathLen = snprintf(path, sizeof(path), "data\\%s", entry.cFileName);
        if (pathLen < 0 || (size_t)pathLen >= sizeof(path)) {
            showStorageError(entry.cFileName);
            ok = 0;
            break;
        }

        char *contents;
        size_t length;
        int status = readSecureFile(path, &contents, &length);
        (void)length;
        if (status != SECURE_FILE_OK) {
            ok = 0;
            break;
        }
        free(contents);
    } while (FindNextFileA(search, &entry));

    DWORD error = GetLastError();
    FindClose(search);
    if (ok && error != ERROR_NO_MORE_FILES) {
        showStorageError("data\\*.dat");
        ok = 0;
    }
    return ok;
}
