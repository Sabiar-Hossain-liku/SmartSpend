#ifndef AUTH_H
#define AUTH_H

#include "common.h"

void setUsersFile(const char *path);
void setOutboxFile(const char *path);
void setSmtpConfigFile(const char *path);
const char *getOutboxFile(void);

void hashPassword(const char *username, const char *password,
                  char *outHash, int outLen);
int  isValidUsername(const char *username);
int  isValidEmail(const char *email);
int  userExists(const char *username);
int  emailExists(const char *email);
int  countUsers(void);

int  registerUser(const char *username, const char *displayName,
                  const char *email, const char *password,
                  int *outSentViaSmtp, char *errMsg, int errLen);

/* Returns: 1 = verified login, -1 = valid password but unverified email, 0 = failed */
int  loginUser(const char *userOrEmail, const char *password,
               User *outUser, char *errMsg, int errLen);

int  verifyUserEmail(const char *userOrEmail, const char *code,
                     User *outUser, char *errMsg, int errLen);
int  resendVerificationCode(const char *userOrEmail, int *outSentViaSmtp,
                            char *errMsg, int errLen);

int  hasSmtpConfig(void);
int  saveSmtpConfig(const char *host, int port,
                    const char *senderEmail, const char *appPassword);
int  loadSmtpConfig(char *host, int hostLen, int *port,
                    char *senderEmail, int emailLen,
                    char *appPassword, int passLen);

#endif /* AUTH_H */
