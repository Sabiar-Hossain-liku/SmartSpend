#ifndef SECURE_STORAGE_H
#define SECURE_STORAGE_H

#include <stddef.h>

enum {
    SECURE_FILE_ERROR = -1,
    SECURE_FILE_MISSING = 0,
    SECURE_FILE_OK = 1
};

int readSecureFile(const char *path, char **data, size_t *length);
int writeSecureFile(const char *path, const char *data, size_t length);
int migrateDataDirectory(void);

#endif
