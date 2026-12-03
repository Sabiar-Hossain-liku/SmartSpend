#include "auth.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static char g_usersFile[256] = USERS_FILE;

void setUsersFile(const char *path) {
    if (path != NULL && path[0] != '\0') {
        strncpy(g_usersFile, path, sizeof(g_usersFile) - 1);
        g_usersFile[sizeof(g_usersFile) - 1] = '\0';
    } else {
        strncpy(g_usersFile, USERS_FILE, sizeof(g_usersFile) - 1);
        g_usersFile[sizeof(g_usersFile) - 1] = '\0';
    }
}

static void ensureUsersDir(void) {
    system("if not exist data mkdir data 2>nul");
}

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

int userExists(const char *username) {
    if (username == NULL || username[0] == '\0') return 0;
    FILE *f = fopen(g_usersFile, "r");
    if (f == NULL) return 0;

    char line[512];
    User u;
    int found = 0;
    while (fgets(line, sizeof(line), f)) {
        if (parseUserLine(line, &u) && strcmp(u.username, username) == 0) {
            found = 1;
            break;
        }
    }
    fclose(f);
    return found;
}

int countUsers(void) {
    FILE *f = fopen(g_usersFile, "r");
    if (f == NULL) return 0;

    char line[512];
    User u;
    int count = 0;
    while (fgets(line, sizeof(line), f)) {
        if (parseUserLine(line, &u)) count++;
    }
    fclose(f);
    return count;
}

static void setErr(char *errMsg, int errLen, const char *msg) {
    if (errMsg && errLen > 0) {
        strncpy(errMsg, msg, errLen - 1);
        errMsg[errLen - 1] = '\0';
    }
}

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
    if (userExists(username)) {
        setErr(errMsg, errLen, "That username is already registered.");
        return 0;
    }

    ensureUsersDir();
    FILE *f = fopen(g_usersFile, "a");
    if (f == NULL) {
        setErr(errMsg, errLen, "Could not open users file for writing.");
        return 0;
    }

    char cleanName[MAX_NAME_LEN];
    const char *rawName = (displayName && displayName[0]) ? displayName : username;
    cleanField(rawName, cleanName, sizeof(cleanName));

    char hash[MAX_HASH_LEN];
    hashPassword(username, password, hash, sizeof(hash));

    time_t now = time(NULL);
    fprintf(f, "%s|%s|%s|%lld\n", username, hash, cleanName, (long long)now);
    fclose(f);

    setErr(errMsg, errLen, "");
    return 1;
}

int loginUser(const char *username, const char *password,
              User *outUser, char *errMsg, int errLen) {
    if (username == NULL || username[0] == '\0' ||
        password == NULL || password[0] == '\0') {
        setErr(errMsg, errLen, "Please enter both username and password.");
        return 0;
    }

    FILE *f = fopen(g_usersFile, "r");
    if (f == NULL) {
        setErr(errMsg, errLen, "No registered accounts yet. Please register first.");
        return 0;
    }

    char hash[MAX_HASH_LEN];
    hashPassword(username, password, hash, sizeof(hash));

    char line[512];
    User u;
    int matched = 0;
    while (fgets(line, sizeof(line), f)) {
        if (parseUserLine(line, &u) &&
            strcmp(u.username, username) == 0 &&
            strcmp(u.passwordHash, hash) == 0) {
            if (outUser != NULL) *outUser = u;
            matched = 1;
            break;
        }
    }
    fclose(f);

    if (!matched) {
        setErr(errMsg, errLen, "Invalid username or password.");
        return 0;
    }

    setErr(errMsg, errLen, "");
    return 1;
}
