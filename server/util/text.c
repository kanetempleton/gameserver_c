#include "text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>

int splitExact(char* s, const char* delim, char** out, int max) {
    int n = 0;
    size_t dl = strlen(delim);
    if (s == NULL || max <= 0)
        return 0;
    out[n++] = s;
    while (n < max) {
        char* hit = strstr(s, delim);
        if (hit == NULL)
            break;
        *hit = '\0';
        s = hit + dl;
        out[n++] = s;
    }
    return n;
}

int validDisplayName(const char* s, int maxLen) {
    size_t len = strlen(s);
    if (len < 1 || (int)len > maxLen)
        return 0;
    if (s[0] == ' ' || s[len - 1] == ' ')
        return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (isalnum(c) || c == ' ' || c == '-' || c == '\'' || c == '.' || c == '!' || c == '?')
            continue;
        return 0;
    }
    return 1;
}

int validFreeText(const char* s, int maxLen) {
    size_t len = strlen(s);
    if (len < 1 || (int)len > maxLen)
        return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c > 126 || strchr(";+|^~\\", c) != NULL)
            return 0;
    }
    return 1;
}

int validArt(const char* s) {
    if (strlen(s) != ART_LEN)
        return 0;
    for (int i = 0; i < ART_LEN; i++) {
        if (strchr(ART_ALPHABET, s[i]) == NULL)
            return 0;
    }
    return 1;
}

int artIsBlank(const char* s) {
    for (int i = 0; s[i]; i++) {
        if (s[i] != '0')
            return 0;
    }
    return 1;
}

int writeFileAtomic(const char* path, const char* data) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE* fp = fopen(tmp, "w");
    if (fp == NULL) {
        perror(tmp);
        return -1;
    }
    size_t len = strlen(data);
    int ok = fwrite(data, 1, len, fp) == len;
    ok = (fclose(fp) == 0) && ok;
    if (!ok || rename(tmp, path) != 0) {
        perror(path);
        unlink(tmp);
        return -1;
    }
    return 0;
}

int readFileInto(const char* path, char* buf, size_t cap) {
    FILE* fp = fopen(path, "r");
    if (fp == NULL)
        return -1;
    size_t n = fread(buf, 1, cap - 1, fp);
    buf[n] = '\0';
    fclose(fp);
    return (int)n;
}

void makeDirs(const char* path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char* p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static int copyFile(const char* from, const char* to) {
    FILE* in = fopen(from, "rb");
    if (in == NULL)
        return -1;
    FILE* out = fopen(to, "wb");
    if (out == NULL) {
        fclose(in);
        return -1;
    }
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
        fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    return 0;
}

void seedMissingFiles(const char* seedDir, const char* dataDir) {
    DIR* d = opendir(seedDir);
    if (d == NULL)
        return;
    makeDirs(dataDir);
    struct dirent* e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.')
            continue;
        char from[512], to[512];
        snprintf(from, sizeof(from), "%s/%s", seedDir, e->d_name);
        snprintf(to, sizeof(to), "%s/%s", dataDir, e->d_name);
        struct stat st;
        if (stat(from, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            seedMissingFiles(from, to);
        } else if (access(to, F_OK) != 0) {
            if (copyFile(from, to) == 0)
                printf("[seed] %s\n", to);
        }
    }
    closedir(d);
}

const char* logSnippet(const char* s) {
    static __thread char buf[132];
    size_t len = strlen(s);
    if (len <= 120)
        return s;
    snprintf(buf, sizeof(buf), "%.100s...(%zu bytes)", s, len);
    return buf;
}
