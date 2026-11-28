/*  Database.c
    Handles login requests by checking if a login file exists for a given
    username and whether the password matches.

    data/login/<username>.txt holds the password hash on its first line,
    followed by "EOF". Passwords are hashed with PBKDF2-SHA256 (see
    util/password.c). Older files that still hold a plaintext password are
    accepted once and upgraded to a hash on that successful login.
*/

#include "Database.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../util/password.h"

int validUsername(const char* user) {
    size_t len = strlen(user);
    if (len < 1 || len > MAXIMUM_USERNAME_LENGTH)
        return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)user[i];
        if (!isalnum(c) && c != '_')
            return 0;
    }
    return 1;
}

int validPassword(const char* pass) {
    size_t len = strlen(pass);
    return len >= 1 && len <= MAXIMUM_PASSWORD_LENGTH;
}

/* Writes the login file for `user` with a freshly hashed password. */
static int writeLoginFile(const char* path, const char* pass) {
    char hash[PASSWORD_HASH_MAX];
    if (password_hash(pass, hash) != 0) {
        printf("[login] could not generate a password hash\n");
        return -1;
    }
    char tmpPath[128];
    snprintf(tmpPath, sizeof(tmpPath), "%s.tmp", path);
    FILE* fp = fopen(tmpPath, "w");
    if (fp == NULL) {
        perror("[login] could not write login file");
        return -1;
    }
    fprintf(fp, "%s\nEOF", hash);
    fclose(fp);
    return rename(tmpPath, path);   /* atomic replace */
}

int loginCheck(char* user, char* pass) {
    if (!validUsername(user) || !validPassword(pass))
        return LOGIN_INVALID;

    char filePath[128];
    snprintf(filePath, sizeof(filePath), "data/login/%s.txt", user);

    FILE* fp = fopen(filePath, "r");
    if (fp == NULL) {
        /* no account yet: create one */
        printf("[login] creating account for %s\n", user);
        if (writeLoginFile(filePath, pass) != 0)
            return LOGIN_INVALID;
        return LOGIN_NEW;
    }

    char stored[256] = {0};
    if (fgets(stored, sizeof(stored), fp) == NULL) {
        fclose(fp);
        return LOGIN_INVALID;
    }
    fclose(fp);
    stored[strcspn(stored, "\r\n")] = '\0';

    if (password_is_hash(stored)) {
        return password_verify(pass, stored) ? LOGIN_SUCCESS : LOGIN_INVALID;
    }

    /* legacy plaintext password: check it, then upgrade the file */
    if (strcmp(stored, pass) != 0)
        return LOGIN_INVALID;
    if (writeLoginFile(filePath, pass) == 0)
        printf("[login] upgraded %s to a hashed password\n", user);
    return LOGIN_SUCCESS;
}

int accountExists(const char* user) {
    if (!validUsername(user))
        return 0;
    char filePath[128];
    snprintf(filePath, sizeof(filePath), "data/login/%s.txt", user);
    return access(filePath, F_OK) == 0;
}

/* New passwords must be typeable on the login screen: lowercase letters
 * and digits only. */
static int typeablePassword(const char* pass) {
    if (!validPassword(pass))
        return 0;
    for (const char* c = pass; *c; c++) {
        if (!(islower((unsigned char)*c) || isdigit((unsigned char)*c)))
            return 0;
    }
    return 1;
}

int changePassword(const char* user, const char* oldPass, const char* newPass) {
    if (!typeablePassword(newPass))
        return -2;
    int r = loginCheck((char*)user, (char*)oldPass);
    if (r != LOGIN_SUCCESS)
        return -1;
    char filePath[128];
    snprintf(filePath, sizeof(filePath), "data/login/%s.txt", user);
    return writeLoginFile(filePath, newPass) == 0 ? 0 : -1;
}
