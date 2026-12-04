#define WIN32_LEAN_AND_MEAN
#undef  UNICODE
#undef  _UNICODE
#include <windows.h>
#include <winhttp.h>

#include "auth.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#if defined(__has_include)
#  if __has_include("dev_mail_config.h")
#    include "dev_mail_config.h"
#  else
#    include "dev_mail_config.example.h"
#  endif
#else
#  include "dev_mail_config.example.h"
#endif

static char g_usersFile[256]  = USERS_FILE;
static char g_outboxFile[256] = MAIL_OUTBOX_FILE;
static char g_smtpFile[256]   = SMTP_CONFIG_FILE;

void setUsersFile(const char *path) {
    if (path != NULL && path[0] != '\0') {
        strncpy(g_usersFile, path, sizeof(g_usersFile) - 1);
        g_usersFile[sizeof(g_usersFile) - 1] = '\0';
    } else {
        strncpy(g_usersFile, USERS_FILE, sizeof(g_usersFile) - 1);
        g_usersFile[sizeof(g_usersFile) - 1] = '\0';
    }
}

void setOutboxFile(const char *path) {
    if (path != NULL && path[0] != '\0') {
        strncpy(g_outboxFile, path, sizeof(g_outboxFile) - 1);
        g_outboxFile[sizeof(g_outboxFile) - 1] = '\0';
    } else {
        strncpy(g_outboxFile, MAIL_OUTBOX_FILE, sizeof(g_outboxFile) - 1);
        g_outboxFile[sizeof(g_outboxFile) - 1] = '\0';
    }
}

void setSmtpConfigFile(const char *path) {
    if (path != NULL && path[0] != '\0') {
        strncpy(g_smtpFile, path, sizeof(g_smtpFile) - 1);
        g_smtpFile[sizeof(g_smtpFile) - 1] = '\0';
    } else {
        strncpy(g_smtpFile, SMTP_CONFIG_FILE, sizeof(g_smtpFile) - 1);
        g_smtpFile[sizeof(g_smtpFile) - 1] = '\0';
    }
}

const char *getOutboxFile(void) {
    return g_outboxFile;
}

static void ensureUsersDir(void) {
    CreateDirectoryA("data", NULL);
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

static int equalsIgnoreCase(const char *a, const char *b) {
    if (a == NULL || b == NULL) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

static void setErr(char *errMsg, int errLen, const char *msg) {
    if (errMsg && errLen > 0) {
        strncpy(errMsg, msg, errLen - 1);
        errMsg[errLen - 1] = '\0';
    }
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

int isValidEmail(const char *email) {
    if (email == NULL) return 0;
    int len = (int)strlen(email);
    if (len < 5 || len >= MAX_EMAIL_LEN) return 0;

    int atPos = -1;
    int dotAfterAt = -1;
    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)email[i];
        if (isspace(c) || c == '|') return 0;
        if (c == '@') {
            if (atPos >= 0 || i == 0) return 0;
            atPos = i;
        } else if (c == '.' && atPos >= 0) {
            dotAfterAt = i;
        }
    }
    if (atPos < 1) return 0;
    if (dotAfterAt <= atPos + 1) return 0;
    if (dotAfterAt >= len - 1) return 0;
    return 1;
}

/*
 * Parse user line:
 *   v2: username|passwordHash|displayName|email|isVerified|verifyCode|createdAt
 *   v1: username|passwordHash|displayName|createdAt (legacy, treated as verified)
 */
static int parseUserLine(const char *line, User *u) {
    char copy[512];
    strncpy(copy, line, sizeof(copy) - 1);
    copy[sizeof(copy) - 1] = '\0';

    int len = (int)strlen(copy);
    while (len > 0 && (copy[len - 1] == '\n' || copy[len - 1] == '\r'))
        copy[--len] = '\0';

    char *fields[7];
    int count = 0;
    char *cur = copy;
    fields[count++] = cur;
    while (count < 7) {
        char *sep = strchr(cur, '|');
        if (!sep) break;
        *sep = '\0';
        cur = sep + 1;
        fields[count++] = cur;
    }

    memset(u, 0, sizeof(*u));
    if (count == 7) {
        strncpy(u->username,     fields[0], MAX_USERNAME_LEN - 1);
        strncpy(u->passwordHash, fields[1], MAX_HASH_LEN - 1);
        strncpy(u->displayName,  fields[2], MAX_NAME_LEN - 1);
        strncpy(u->email,        fields[3], MAX_EMAIL_LEN - 1);
        u->isVerified = atoi(fields[4]);
        strncpy(u->verifyCode,   fields[5], MAX_CODE_LEN - 1);
        u->createdAt  = (time_t)atoll(fields[6]);
        return 1;
    }
    if (count == 4) {
        strncpy(u->username,     fields[0], MAX_USERNAME_LEN - 1);
        strncpy(u->passwordHash, fields[1], MAX_HASH_LEN - 1);
        strncpy(u->displayName,  fields[2], MAX_NAME_LEN - 1);
        u->email[0]      = '\0';
        u->isVerified    = 1;
        u->verifyCode[0] = '\0';
        u->createdAt     = (time_t)atoll(fields[3]);
        return 1;
    }
    return 0;
}

static int loadAllUsers(User **outUsers, int *outCount) {
    *outUsers = NULL;
    *outCount = 0;
    FILE *f = fopen(g_usersFile, "r");
    if (f == NULL) return 0;

    int cap = 16;
    User *arr = malloc(cap * sizeof(User));
    if (arr == NULL) {
        fclose(f);
        return 0;
    }

    char line[512];
    int cnt = 0;
    User u;
    while (fgets(line, sizeof(line), f)) {
        if (!parseUserLine(line, &u)) continue;
        if (cnt >= cap) {
            cap *= 2;
            User *tmp = realloc(arr, cap * sizeof(User));
            if (tmp == NULL) break;
            arr = tmp;
        }
        arr[cnt++] = u;
    }
    fclose(f);
    *outUsers = arr;
    *outCount = cnt;
    return 1;
}

static int saveAllUsers(const User *users, int count) {
    ensureUsersDir();
    FILE *f = fopen(g_usersFile, "w");
    if (f == NULL) return 0;

    for (int i = 0; i < count; i++) {
        const User *u = &users[i];
        char name[MAX_NAME_LEN], mail[MAX_EMAIL_LEN], code[MAX_CODE_LEN];
        cleanField(u->displayName, name, sizeof(name));
        cleanField(u->email,       mail, sizeof(mail));
        cleanField(u->verifyCode,  code, sizeof(code));

        fprintf(f, "%s|%s|%s|%s|%d|%s|%lld\n",
                u->username, u->passwordHash, name, mail,
                u->isVerified, code, (long long)u->createdAt);
    }
    fclose(f);
    return 1;
}

static int matchUserLogin(const User *u, const char *userOrEmail) {
    if (strcmp(u->username, userOrEmail) == 0) return 1;
    if (u->email[0] != '\0' && equalsIgnoreCase(u->email, userOrEmail)) return 1;
    return 0;
}

int userExists(const char *username) {
    if (username == NULL || username[0] == '\0') return 0;
    User *users = NULL;
    int count = 0;
    loadAllUsers(&users, &count);
    int found = 0;
    for (int i = 0; i < count; i++) {
        if (strcmp(users[i].username, username) == 0) {
            found = 1;
            break;
        }
    }
    free(users);
    return found;
}

int emailExists(const char *email) {
    if (email == NULL || email[0] == '\0') return 0;
    User *users = NULL;
    int count = 0;
    loadAllUsers(&users, &count);
    int found = 0;
    for (int i = 0; i < count; i++) {
        if (users[i].email[0] != '\0' && equalsIgnoreCase(users[i].email, email)) {
            found = 1;
            break;
        }
    }
    free(users);
    return found;
}

int countUsers(void) {
    User *users = NULL;
    int count = 0;
    loadAllUsers(&users, &count);
    free(users);
    return count;
}

static void generateVerifyCode(char *buf, int bufLen) {
    static int seeded = 0;
    if (!seeded) {
        srand((unsigned int)(time(NULL) ^ (unsigned long)clock()));
        seeded = 1;
    }
    int code = 100000 + (rand() % 900000);
    snprintf(buf, bufLen, "%06d", code);
}

static void stripSpaces(const char *src, char *dst, int maxLen) {
    int j = 0;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (int i = 0; src[i] != '\0' && j < maxLen - 1; i++) {
        if (src[i] != ' ' && src[i] != '\t')
            dst[j++] = src[i];
    }
    dst[j] = '\0';
}

static int isIsolatedTestMode(void) {
    return (strcmp(g_smtpFile, SMTP_CONFIG_FILE) != 0);
}

static int loadSmtpFileConfig(char *host, int hostLen, int *port,
                              char *senderEmail, int emailLen,
                              char *appPassword, int passLen) {
    FILE *f = fopen(g_smtpFile, "r");
    if (f == NULL) return 0;

    char line[512];
    int ok = 0;
    if (fgets(line, sizeof(line), f)) {
        int len = (int)strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';

        char *p1 = strchr(line, '|');
        char *p2 = p1 ? strchr(p1 + 1, '|') : NULL;
        char *p3 = p2 ? strchr(p2 + 1, '|') : NULL;
        if (p1 && p2 && p3) {
            *p1++ = '\0';
            *p2++ = '\0';
            *p3++ = '\0';
            if (host && hostLen > 0) {
                strncpy(host, line, hostLen - 1);
                host[hostLen - 1] = '\0';
            }
            if (port) *port = atoi(p1);
            if (senderEmail && emailLen > 0) {
                strncpy(senderEmail, p2, emailLen - 1);
                senderEmail[emailLen - 1] = '\0';
            }
            if (appPassword && passLen > 0) {
                stripSpaces(p3, appPassword, passLen);
            }
            if (line[0] && atoi(p1) > 0 && p2[0] && p3[0]) ok = 1;
        }
    }
    fclose(f);
    return ok;
}

static int resolveDevSmtp(char *host, int hostLen, int *port,
                          char *senderEmail, int emailLen,
                          char *appPassword, int passLen) {
    if (loadSmtpFileConfig(host, hostLen, port,
                           senderEmail, emailLen, appPassword, passLen)) {
        return 1;
    }
    if (isIsolatedTestMode()) return 0;

    const char *envUser = getenv("SMARTSPEND_SMTP_USER");
    const char *envPass = getenv("SMARTSPEND_SMTP_PASS");
    const char *envHost = getenv("SMARTSPEND_SMTP_HOST");
    const char *envPort = getenv("SMARTSPEND_SMTP_PORT");
    if (envUser && envUser[0] && envPass && envPass[0]) {
        strncpy(host, (envHost && envHost[0]) ? envHost : "smtp.gmail.com", hostLen - 1);
        host[hostLen - 1] = '\0';
        *port = (envPort && atoi(envPort) > 0) ? atoi(envPort) : 587;
        strncpy(senderEmail, envUser, emailLen - 1);
        senderEmail[emailLen - 1] = '\0';
        stripSpaces(envPass, appPassword, passLen);
        return 1;
    }

    if (DEV_SMTP_USER[0] != '\0' && DEV_SMTP_PASS[0] != '\0') {
        strncpy(host, DEV_SMTP_HOST[0] ? DEV_SMTP_HOST : "smtp.gmail.com", hostLen - 1);
        host[hostLen - 1] = '\0';
        *port = (DEV_SMTP_PORT > 0) ? DEV_SMTP_PORT : 587;
        strncpy(senderEmail, DEV_SMTP_USER, emailLen - 1);
        senderEmail[emailLen - 1] = '\0';
        stripSpaces(DEV_SMTP_PASS, appPassword, passLen);
        return 1;
    }
    return 0;
}

static int resolveDevBrevo(char *apiKey, int keyLen,
                           char *senderEmail, int emailLen,
                           char *senderName, int nameLen) {
    if (isIsolatedTestMode()) return 0;

    const char *envKey  = getenv("SMARTSPEND_BREVO_KEY");
    const char *envFrom = getenv("SMARTSPEND_SENDER_EMAIL");
    if (envKey && envKey[0] && envFrom && envFrom[0]) {
        strncpy(apiKey, envKey, keyLen - 1);
        apiKey[keyLen - 1] = '\0';
        strncpy(senderEmail, envFrom, emailLen - 1);
        senderEmail[emailLen - 1] = '\0';
        strncpy(senderName, "SmartSpend", nameLen - 1);
        senderName[nameLen - 1] = '\0';
        return 1;
    }

    if (DEV_BREVO_API_KEY[0] != '\0' && DEV_SENDER_EMAIL[0] != '\0') {
        strncpy(apiKey, DEV_BREVO_API_KEY, keyLen - 1);
        apiKey[keyLen - 1] = '\0';
        strncpy(senderEmail, DEV_SENDER_EMAIL, emailLen - 1);
        senderEmail[emailLen - 1] = '\0';
        strncpy(senderName, DEV_SENDER_NAME[0] ? DEV_SENDER_NAME : "SmartSpend", nameLen - 1);
        senderName[nameLen - 1] = '\0';
        return 1;
    }
    return 0;
}

int hasSmtpConfig(void) {
    char a[128], b[MAX_EMAIL_LEN], c[128];
    int port = 0;
    if (resolveDevBrevo(a, sizeof(a), b, sizeof(b), c, sizeof(c))) return 1;
    if (resolveDevSmtp(a, sizeof(a), &port, b, sizeof(b), c, sizeof(c))) return 1;
    return 0;
}

static void jsonEscape(const char *src, char *dst, int maxLen) {
    int j = 0;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (int i = 0; src[i] != '\0' && j < maxLen - 3; i++) {
        char c = src[i];
        if (c == '"' || c == '\\') {
            dst[j++] = '\\';
            dst[j++] = c;
        } else if (c == '\n') {
            dst[j++] = '\\';
            dst[j++] = 'n';
        } else if (c == '\r') {
            continue;
        } else {
            dst[j++] = c;
        }
    }
    dst[j] = '\0';
}

/* Pure C HTTPS email delivery via Brevo Transactional Email API (WinHTTP). */
static int sendViaBrevo(const User *u, char *errNote, int errNoteLen) {
    char apiKey[192], senderEmail[MAX_EMAIL_LEN], senderName[MAX_NAME_LEN];
    if (!resolveDevBrevo(apiKey, sizeof(apiKey),
                         senderEmail, sizeof(senderEmail),
                         senderName, sizeof(senderName))) {
        return 0;
    }

    char escName[128], escToName[128], escBody[512];
    char rawBody[384];
    snprintf(rawBody, sizeof(rawBody),
             "Hello %s,\n\nYour SmartSpend verification code is: %s\n\n"
             "Enter this 6-digit code in SmartSpend to verify @%s.",
             u->displayName, u->verifyCode, u->username);

    jsonEscape(senderName,     escName,   sizeof(escName));
    jsonEscape(u->displayName, escToName, sizeof(escToName));
    jsonEscape(rawBody,        escBody,   sizeof(escBody));

    char json[1536];
    snprintf(json, sizeof(json),
             "{\"sender\":{\"name\":\"%s\",\"email\":\"%s\"},"
             "\"to\":[{\"email\":\"%s\",\"name\":\"%s\"}],"
             "\"subject\":\"SmartSpend - Verify Your Email\","
             "\"textContent\":\"%s\"}",
             escName, senderEmail, u->email, escToName, escBody);

    wchar_t hdrs[384];
    char hdrNarrow[384];
    snprintf(hdrNarrow, sizeof(hdrNarrow),
             "api-key: %s\r\nContent-Type: application/json\r\nAccept: application/json\r\n",
             apiKey);
    MultiByteToWideChar(CP_UTF8, 0, hdrNarrow, -1, hdrs, 384);

    HINTERNET hSession = WinHttpOpen(L"SmartSpend/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return 0;

    HINTERNET hConnect = WinHttpConnect(hSession, L"api.brevo.com",
                                        INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET hRequest = hConnect ? WinHttpOpenRequest(
        hConnect, L"POST", L"/v3/smtp/email", NULL,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;

    int ok = 0;
    if (hRequest) {
        DWORD jsonLen = (DWORD)strlen(json);
        if (WinHttpSendRequest(hRequest, hdrs, (DWORD)-1L,
                               json, jsonLen, jsonLen, 0) &&
            WinHttpReceiveResponse(hRequest, NULL)) {
            DWORD statusCode = 0, sz = sizeof(statusCode);
            WinHttpQueryHeaders(hRequest,
                                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX,
                                &statusCode, &sz, WINHTTP_NO_HEADER_INDEX);
            if (statusCode >= 200 && statusCode < 300) {
                ok = 1;
            } else if (errNote && errNoteLen > 0) {
                snprintf(errNote, errNoteLen, "Brevo HTTP %lu", (unsigned long)statusCode);
            }
        }
    }

    if (hRequest) WinHttpCloseHandle(hRequest);
    if (hConnect) WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

/* Silent SMTP delivery using Windows TLS without flashing a console window. */
static int sendViaSmtp(const User *u, char *errNote, int errNoteLen) {
    char host[128], sender[MAX_EMAIL_LEN], pass[128];
    int port = 587;
    if (errNote && errNoteLen > 0) errNote[0] = '\0';
    if (!resolveDevSmtp(host, sizeof(host), &port,
                        sender, sizeof(sender), pass, sizeof(pass))) {
        return 0;
    }

    char portBuf[16], body[512];
    snprintf(portBuf, sizeof(portBuf), "%d", port);
    snprintf(body, sizeof(body),
             "Hello %s,\n\nYour SmartSpend email verification code is: %s\n\n"
             "Enter this code in SmartSpend to activate your account (@%s).\n",
             u->displayName, u->verifyCode, u->username);

    SetEnvironmentVariableA("SS_SMTP_HOST", host);
    SetEnvironmentVariableA("SS_SMTP_PORT", portBuf);
    SetEnvironmentVariableA("SS_SMTP_USER", sender);
    SetEnvironmentVariableA("SS_SMTP_PASS", pass);
    SetEnvironmentVariableA("SS_MAIL_TO",   u->email);
    SetEnvironmentVariableA("SS_MAIL_BODY", body);

    char cmdLine[1024];
    snprintf(cmdLine, sizeof(cmdLine),
        "powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -Command \""
        "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; "
        "$sec = ConvertTo-SecureString $env:SS_SMTP_PASS -AsPlainText -Force; "
        "$cred = New-Object System.Management.Automation.PSCredential($env:SS_SMTP_USER, $sec); "
        "$mail = New-Object System.Net.Mail.MailMessage($env:SS_SMTP_USER, $env:SS_MAIL_TO, "
        "'SmartSpend - Verify Your Email', $env:SS_MAIL_BODY); "
        "$smtp = New-Object System.Net.Mail.SmtpClient($env:SS_SMTP_HOST, [int]$env:SS_SMTP_PORT); "
        "$smtp.EnableSsl = $true; $smtp.Credentials = $cred; $smtp.Timeout = 15000; "
        "try { $smtp.Send($mail); exit 0 } catch { Write-Error $_.Exception.Message; exit 1 }\"");

    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    HANDLE hErrFile = CreateFileA("data\\smtp_err.tmp", GENERIC_WRITE,
                                  FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, NULL);

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    if (hErrFile != INVALID_HANDLE_VALUE) {
        si.dwFlags    = STARTF_USESTDHANDLES;
        si.hStdError  = hErrFile;
        si.hStdOutput = hErrFile;
    }

    DWORD exitCode = 1;
    if (CreateProcessA(NULL, cmdLine, NULL, NULL, TRUE,
                       CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 20000);
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }

    if (hErrFile != INVALID_HANDLE_VALUE) CloseHandle(hErrFile);

    if (exitCode != 0 && errNote && errNoteLen > 0) {
        FILE *ef = fopen("data\\smtp_err.tmp", "r");
        if (ef) {
            size_t n = fread(errNote, 1, errNoteLen - 1, ef);
            errNote[n] = '\0';
            fclose(ef);
            for (size_t i = 0; i < n; i++) {
                if (errNote[i] == '\n' || errNote[i] == '\r') errNote[i] = ' ';
            }
        }
    }
    remove("data\\smtp_err.tmp");

    SetEnvironmentVariableA("SS_SMTP_PASS", NULL);
    SetEnvironmentVariableA("SS_SMTP_USER", NULL);
    SetEnvironmentVariableA("SS_MAIL_BODY", NULL);
    return (exitCode == 0) ? 1 : 0;
}

static int sendVerificationMail(const User *u, int *outSentReal) {
    ensureUsersDir();
    if (outSentReal) *outSentReal = 0;

    char errNote[256] = {0};
    int sentOk = sendViaBrevo(u, errNote, sizeof(errNote));
    const char *method = "Brevo API";
    if (!sentOk) {
        sentOk = sendViaSmtp(u, errNote, sizeof(errNote));
        method = "SMTP";
    }
    if (outSentReal) *outSentReal = sentOk;

    FILE *f = fopen(g_outboxFile, "a");
    if (f == NULL) return 0;

    time_t now = time(NULL);
    char dtBuf[24];
    formatDateTime(now, dtBuf, sizeof(dtBuf));

    fprintf(f, "====================================================\n");
    fprintf(f, "Date:    %s\n", dtBuf);
    fprintf(f, "To:      %s <%s>\n", u->displayName, u->email);
    fprintf(f, "Subject: SmartSpend - Verify Your Email\n");
    if (sentOk) {
        fprintf(f, "Status:  Sent via %s\n", method);
    } else if (hasSmtpConfig()) {
        fprintf(f, "Status:  Mail delivery failed (%s) - saved locally\n",
                errNote[0] ? errNote : "connection/auth error");
    } else {
        fprintf(f, "Status:  Saved to local outbox (developer mail not configured)\n");
    }
    fprintf(f, "----------------------------------------------------\n");
    fprintf(f, "Hello %s,\n\n", u->displayName);
    fprintf(f, "Your verification code for @%s is: %s\n",
            u->username, u->verifyCode);
    fprintf(f, "====================================================\n\n");
    fclose(f);
    return 1;
}

int registerUser(const char *username, const char *displayName,
                 const char *email, const char *password,
                 int *outSentViaSmtp, char *errMsg, int errLen) {
    if (!isValidUsername(username)) {
        setErr(errMsg, errLen,
               "Username must be 3-31 chars (letters, digits, _, -, .).");
        return 0;
    }
    if (!isValidEmail(email)) {
        setErr(errMsg, errLen, "Please enter a valid email address.");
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
    if (emailExists(email)) {
        setErr(errMsg, errLen, "That email address is already registered.");
        return 0;
    }

    User *users = NULL;
    int count = 0;
    loadAllUsers(&users, &count);

    User *expanded = realloc(users, (count + 1) * sizeof(User));
    if (expanded == NULL) {
        free(users);
        setErr(errMsg, errLen, "Memory allocation failed.");
        return 0;
    }
    users = expanded;

    User *u = &users[count];
    memset(u, 0, sizeof(*u));
    strncpy(u->username, username, MAX_USERNAME_LEN - 1);

    const char *rawName = (displayName && displayName[0]) ? displayName : username;
    cleanField(rawName, u->displayName, sizeof(u->displayName));
    cleanField(email,   u->email,       sizeof(u->email));
    hashPassword(username, password, u->passwordHash, sizeof(u->passwordHash));
    u->isVerified = 0;
    generateVerifyCode(u->verifyCode, sizeof(u->verifyCode));
    u->createdAt  = time(NULL);

    if (!saveAllUsers(users, count + 1)) {
        free(users);
        setErr(errMsg, errLen, "Could not save user registration.");
        return 0;
    }

    sendVerificationMail(u, outSentViaSmtp);
    free(users);
    setErr(errMsg, errLen, "");
    return 1;
}

int loginUser(const char *userOrEmail, const char *password,
              User *outUser, char *errMsg, int errLen) {
    if (userOrEmail == NULL || userOrEmail[0] == '\0' ||
        password == NULL || password[0] == '\0') {
        setErr(errMsg, errLen, "Please enter both username/email and password.");
        return 0;
    }

    User *users = NULL;
    int count = 0;
    if (!loadAllUsers(&users, &count) || count == 0) {
        free(users);
        setErr(errMsg, errLen, "No registered accounts yet. Please register first.");
        return 0;
    }

    int result = 0;
    for (int i = 0; i < count; i++) {
        if (!matchUserLogin(&users[i], userOrEmail)) continue;

        char hash[MAX_HASH_LEN];
        hashPassword(users[i].username, password, hash, sizeof(hash));
        if (strcmp(users[i].passwordHash, hash) == 0) {
            if (outUser != NULL) *outUser = users[i];
            if (users[i].isVerified) {
                result = 1;
                setErr(errMsg, errLen, "");
            } else {
                result = -1;
                setErr(errMsg, errLen,
                       "Email not verified yet. Enter your verification code.");
            }
            break;
        }
    }
    free(users);

    if (result == 0) {
        setErr(errMsg, errLen, "Invalid username/email or password.");
    }
    return result;
}

int verifyUserEmail(const char *userOrEmail, const char *code,
                    User *outUser, char *errMsg, int errLen) {
    if (userOrEmail == NULL || code == NULL || code[0] == '\0') {
        setErr(errMsg, errLen, "Please enter the verification code.");
        return 0;
    }

    User *users = NULL;
    int count = 0;
    if (!loadAllUsers(&users, &count)) {
        setErr(errMsg, errLen, "No registered accounts found.");
        return 0;
    }

    int verified = 0;
    for (int i = 0; i < count; i++) {
        if (!matchUserLogin(&users[i], userOrEmail)) continue;

        if (users[i].isVerified) {
            if (outUser) *outUser = users[i];
            verified = 1;
            break;
        }
        if (strcmp(users[i].verifyCode, code) == 0) {
            users[i].isVerified    = 1;
            users[i].verifyCode[0] = '\0';
            if (saveAllUsers(users, count)) {
                if (outUser) *outUser = users[i];
                verified = 1;
            }
            break;
        }
    }
    free(users);

    if (!verified) {
        setErr(errMsg, errLen, "Invalid verification code. Please try again.");
        return 0;
    }
    setErr(errMsg, errLen, "");
    return 1;
}

int resendVerificationCode(const char *userOrEmail, int *outSentViaSmtp,
                           char *errMsg, int errLen) {
    if (userOrEmail == NULL || userOrEmail[0] == '\0') {
        setErr(errMsg, errLen, "User not specified.");
        return 0;
    }

    User *users = NULL;
    int count = 0;
    if (!loadAllUsers(&users, &count)) {
        setErr(errMsg, errLen, "No registered accounts found.");
        return 0;
    }

    int found = 0;
    for (int i = 0; i < count; i++) {
        if (!matchUserLogin(&users[i], userOrEmail)) continue;
        generateVerifyCode(users[i].verifyCode, sizeof(users[i].verifyCode));
        users[i].isVerified = 0;
        if (saveAllUsers(users, count)) {
            sendVerificationMail(&users[i], outSentViaSmtp);
            found = 1;
        }
        break;
    }
    free(users);

    if (!found) {
        setErr(errMsg, errLen, "Account not found.");
        return 0;
    }
    setErr(errMsg, errLen, "");
    return 1;
}
