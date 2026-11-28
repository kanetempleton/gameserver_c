#ifndef H_DATABASE
#define H_DATABASE
#define LOGIN_SUCCESS 420
#define LOGIN_INVALID 666
#define LOGIN_NEW 69
#define INVALID_CLIENT 6050
#define MAXIMUM_USERNAME_LENGTH 12
#define MAXIMUM_PASSWORD_LENGTH 20
int loginCheck(char* user,char*pass);
int validUsername(const char* user);  /* 1-12 chars: letters, digits, _ */
int validPassword(const char* pass);  /* 1-20 chars */
int accountExists(const char* user);
/* 0 = changed, -1 = old password wrong, -2 = new password not allowed */
int changePassword(const char* user, const char* oldPass, const char* newPass);
#endif
