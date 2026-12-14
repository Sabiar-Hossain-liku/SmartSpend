#include "auth.h"
#include "secure_storage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static char g_usersFile[256] = USERS_FILE;

/* Override the path to the encrypted users database (NULL resets to default). */
void setUsersFile(const char *path) {
    if (path != NULL && path[0] != '\0') {
        strncpy(g_usersFile, path, sizeof(g_usersFile) - 1);
        g_usersFile[sizeof(g_usersFile) - 1] = '\0';
    } else {
        strncpy(g_usersFile, USERS_FILE, sizeof(g_usersFile) - 1);
        g_usersFile[sizeof(g_usersFile) - 1] = '\0';
    }
}

/* Ensure the local data/ directory exists before writing account files. */
static void ensureUsersDir(void) {
    system("if not exist data mkdir data 2>nul");
}

/* Copy a field string while replacing pipe/newline delimiters with spaces. */
static void cleanField(const char *src, char *dst, int maxLen) {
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

/* Compute a salted 128-bit FNV-1a mix encoded as 24 hex characters. */
void hashPassword(const char *username, const char *password,
                  char *outHash, int outLen) {
    unsigned long long h1 = 14695981039346656037ULL;
    unsigned long long h2 = 1099511628211ULL;

    if (username != NULL) {
        for (int i = 0; username[i] != '\0'; i++) {
            h1 ^= (unsigned char)username[i];
            h1 *= 1099511628211ULL;
            h2 = (h2 * 131ULL) + (unsigned char)username[i];
        }
    }
    h1 ^= 0x5A;
    h2 ^= 0xA5;

    if (password != NULL) {
        for (int i = 0; password[i] != '\0'; i++) {
            h1 ^= (unsigned char)password[i];
            h1 *= 1099511628211ULL;
            h2 ^= (unsigned char)password[i];
            h2 *= 14695981039346656037ULL;
        }
    }

    snprintf(outHash, outLen, "%016llx%08llx", h1, h2 & 0xFFFFFFFFULL);
}

/* Return 1 if username has valid length (3-31) and allowed characters. */
int isValidUsername(const char *username) {
    if (username == NULL) return 0;
    int len = (int)strlen(username);
    if (len < 3 || len >= MAX_USERNAME_LEN) return 0;

    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)username[i];
        if (!isalnum(c) && c != '_' && c != '-' && c != '.')
            return 0;
    }
    return 1;
}

/* Parse a pipe-delimited user record line into a User struct. */
static int parseUserLine(const char *line, User *u) {
    char copy[512];
    strncpy(copy, line, sizeof(copy) - 1);
    copy[sizeof(copy) - 1] = '\0';

    int len = (int)strlen(copy);
    while (len > 0 && (copy[len - 1] == '\n' || copy[len - 1] == '\r'))
        copy[--len] = '\0';

    char *p1 = strchr(copy, '|');
    if (!p1) return 0;
    *p1++ = '\0';

    char *p2 = strchr(p1, '|');
    if (!p2) return 0;
    *p2++ = '\0';

    char *p3 = strchr(p2, '|');
    if (!p3) return 0;
    *p3++ = '\0';

    strncpy(u->username, copy, MAX_USERNAME_LEN - 1);
    u->username[MAX_USERNAME_LEN - 1] = '\0';

    strncpy(u->passwordHash, p1, MAX_HASH_LEN - 1);
    u->passwordHash[MAX_HASH_LEN - 1] = '\0';

    strncpy(u->displayName, p2, MAX_NAME_LEN - 1);
    u->displayName[MAX_NAME_LEN - 1] = '\0';

    u->createdAt = (time_t)atoll(p3);
    return 1;
}

/* Return 1 if username exists, 0 if missing, or -1 on storage read error. */
int userExists(const char *username) {
    if (username == NULL || username[0] == '\0') return 0;
    char *contents;
    size_t length;
    int status = readSecureFile(g_usersFile, &contents, &length);
    (void)length;
    if (status != SECURE_FILE_OK)
        return status == SECURE_FILE_MISSING ? 0 : -1;

    char *cursor = contents;
    User u;
    int found = 0;
    while (cursor != NULL && *cursor != '\0') {
        char *line = cursor;
        char *newline = strchr(cursor, '\n');
        if (newline != NULL) {
            *newline = '\0';
            cursor = newline + 1;
        } else {
            cursor = NULL;
        }
        size_t lineLen = strlen(line);
        if (lineLen > 0 && line[lineLen - 1] == '\r')
            line[lineLen - 1] = '\0';
        if (parseUserLine(line, &u) && strcmp(u.username, username) == 0) {
            found = 1;
            break;
        }
    }
    free(contents);
    return found;
}

/* Return the total number of registered users, or -1 on storage error. */
int countUsers(void) {
    char *contents;
    size_t length;
    int status = readSecureFile(g_usersFile, &contents, &length);
    (void)length;
    if (status != SECURE_FILE_OK)
        return status == SECURE_FILE_MISSING ? 0 : -1;

    char *cursor = contents;
    User u;
    int count = 0;
    while (cursor != NULL && *cursor != '\0') {
        char *line = cursor;
        char *newline = strchr(cursor, '\n');
        if (newline != NULL) {
            *newline = '\0';
            cursor = newline + 1;
        } else {
            cursor = NULL;
        }
        size_t lineLen = strlen(line);
        if (lineLen > 0 && line[lineLen - 1] == '\r')
            line[lineLen - 1] = '\0';
        if (parseUserLine(line, &u)) count++;
    }
    free(contents);
    return count;
}

/* Copy an error message into errMsg if a non-empty buffer was provided. */
static void setErr(char *errMsg, int errLen, const char *msg) {
    if (errMsg && errLen > 0) {
        strncpy(errMsg, msg, errLen - 1);
        errMsg[errLen - 1] = '\0';
    }
}

/* Validate credentials and create a new encrypted user record. */
int registerUser(const char *username, const char *displayName,
                 const char *password, char *errMsg, int errLen) {
    if (!isValidUsername(username)) {
        setErr(errMsg, errLen,
               "Username must be 3-31 chars (letters, digits, _, -, .).");
        return 0;
    }
    if (password == NULL || strlen(password) < 4) {
        setErr(errMsg, errLen, "Password must be at least 4 characters.");
        return 0;
    }
    char *contents;
    size_t contentsLen;
    int readStatus = readSecureFile(g_usersFile, &contents, &contentsLen);
    if (readStatus == SECURE_FILE_ERROR) {
        setErr(errMsg, errLen, "Could not read the protected account data.");
        return 0;
    }
    if (readStatus == SECURE_FILE_MISSING) {
        contents = (char *)calloc(1, 1);
        contentsLen = 0;
        if (contents == NULL) {
            setErr(errMsg, errLen, "Could not allocate account data.");
            return 0;
        }
    } else {
        int exists = userExists(username);
        if (exists != 0) {
            free(contents);
            if (exists < 0)
                setErr(errMsg, errLen, "Could not read the protected account data.");
            else
                setErr(errMsg, errLen, "That username is already registered.");
            return 0;
        }
    }

    ensureUsersDir();

    char cleanName[MAX_NAME_LEN];
    const char *rawName = (displayName && displayName[0]) ? displayName : username;
    cleanField(rawName, cleanName, sizeof(cleanName));

    char hash[MAX_HASH_LEN];
    hashPassword(username, password, hash, sizeof(hash));

    time_t now = time(NULL);
    char record[512];
    int recordLen = snprintf(record, sizeof(record), "%s|%s|%s|%lld\n",
                             username, hash, cleanName, (long long)now);
    if (recordLen < 0 || (size_t)recordLen >= sizeof(record)) {
        free(contents);
        setErr(errMsg, errLen, "Could not format account data.");
        return 0;
    }

    char *expanded = (char *)realloc(contents, contentsLen + (size_t)recordLen + 1);
    if (expanded == NULL) {
        free(contents);
        setErr(errMsg, errLen, "Could not allocate account data.");
        return 0;
    }
    memcpy(expanded + contentsLen, record, (size_t)recordLen + 1);
    int writeStatus = writeSecureFile(g_usersFile, expanded,
                                      contentsLen + (size_t)recordLen);
    free(expanded);
    if (writeStatus != SECURE_FILE_OK) {
        setErr(errMsg, errLen, "Could not encrypt or save account data.");
        return 0;
    }

    setErr(errMsg, errLen, "");
    return 1;
}

/* Verify username and password against stored records and populate outUser. */
int loginUser(const char *username, const char *password,
              User *outUser, char *errMsg, int errLen) {
    if (username == NULL || username[0] == '\0' ||
        password == NULL || password[0] == '\0') {
        setErr(errMsg, errLen, "Please enter both username and password.");
        return 0;
    }

    char *contents;
    size_t length;
    int status = readSecureFile(g_usersFile, &contents, &length);
    (void)length;
    if (status == SECURE_FILE_MISSING) {
        setErr(errMsg, errLen, "No registered accounts yet. Please register first.");
        return 0;
    }
    if (status != SECURE_FILE_OK) {
        setErr(errMsg, errLen, "Could not read the protected account data.");
        return 0;
    }

    char hash[MAX_HASH_LEN];
    hashPassword(username, password, hash, sizeof(hash));

    char *cursor = contents;
    User u;
    int matched = 0;
    while (cursor != NULL && *cursor != '\0') {
        char *line = cursor;
        char *newline = strchr(cursor, '\n');
        if (newline != NULL) {
            *newline = '\0';
            cursor = newline + 1;
        } else {
            cursor = NULL;
        }
        size_t lineLen = strlen(line);
        if (lineLen > 0 && line[lineLen - 1] == '\r')
            line[lineLen - 1] = '\0';
        if (parseUserLine(line, &u) &&
            strcmp(u.username, username) == 0 &&
            strcmp(u.passwordHash, hash) == 0) {
            if (outUser != NULL) *outUser = u;
            matched = 1;
            break;
        }
    }
    free(contents);

    if (!matched) {
        setErr(errMsg, errLen, "Invalid username or password.");
        return 0;
    }

    setErr(errMsg, errLen, "");
    return 1;
}
