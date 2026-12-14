#ifndef AUTH_H
#define AUTH_H

#include "common.h"

void setUsersFile(const char *path);
void hashPassword(const char *username, const char *password,
                  char *outHash, int outLen);
int  isValidUsername(const char *username);
int  userExists(const char *username);
int  countUsers(void);
int  registerUser(const char *username, const char *displayName,
                  const char *password, char *errMsg, int errLen);
int  loginUser(const char *username, const char *password,
               User *outUser, char *errMsg, int errLen);

#endif /* AUTH_H */
