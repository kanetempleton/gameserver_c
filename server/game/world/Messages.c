#include "Messages.h"
#include "../../util/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PM_DIR "data/messages"
#define MAX_CONVOS 200

typedef struct {
    char other[13];
    int unread;
    long last;
} Convo;

static void convoPath(const char* a, const char* b, char* out, int cap) {
    if (strcmp(a, b) > 0) {
        const char* t = a; a = b; b = t;
    }
    snprintf(out, cap, PM_DIR "/%s__%s.txt", a, b);
}

static int loadInbox(const char* name, Convo* c) {
    char path[96];
    snprintf(path, sizeof(path), PM_DIR "/inbox/%s.txt", name);
    FILE* fp = fopen(path, "r");
    if (fp == NULL)
        return 0;
    int n = 0;
    char line[128];
    while (fgets(line, sizeof(line), fp) && n < MAX_CONVOS) {
        if (sscanf(line, "%12s %d %ld", c[n].other, &c[n].unread, &c[n].last) == 3)
            n++;
    }
    fclose(fp);
    return n;
}

static void saveInbox(const char* name, Convo* c, int n) {
    char path[96];
    snprintf(path, sizeof(path), PM_DIR "/inbox/%s.txt", name);
    char* out = malloc((size_t)n * 48 + 16);
    size_t len = 0;
    out[0] = '\0';
    for (int i = 0; i < n; i++)
        len += sprintf(out + len, "%s %d %ld\n", c[i].other, c[i].unread, c[i].last);
    makeDirs(PM_DIR "/inbox");
    writeFileAtomic(path, out);
    free(out);
}

/* Moves (or adds) the conversation with `other` to the top of name's inbox. */
static void touchInbox(const char* name, const char* other, int addUnread, long when) {
    Convo c[MAX_CONVOS + 1];
    int n = loadInbox(name, c);
    Convo top = {{0}, 0, when};
    snprintf(top.other, sizeof(top.other), "%s", other);
    for (int i = 0; i < n; i++) {
        if (strcmp(c[i].other, other) == 0) {
            top.unread = c[i].unread;
            memmove(&c[i], &c[i + 1], (n - i - 1) * sizeof(Convo));
            n--;
            break;
        }
    }
    top.unread += addUnread;
    memmove(&c[1], &c[0], n * sizeof(Convo));
    c[0] = top;
    n++;
    if (n > MAX_CONVOS)
        n = MAX_CONVOS;
    saveInbox(name, c, n);
}

int pm_store(const char* from, const char* to, const char* text, long when) {
    char path[96];
    convoPath(from, to, path, sizeof(path));
    makeDirs(PM_DIR);
    /* keep the file from growing forever: rewrite with the newest PM_KEEP */
    static char buf[PM_KEEP * 2 * 160];
    int len = readFileInto(path, buf, sizeof(buf) - 200);
    if (len < 0)
        len = 0;
    int lines = 0;
    for (int i = 0; i < len; i++)
        if (buf[i] == '\n') lines++;
    char* start = buf;
    while (lines >= PM_KEEP) {
        char* nl = strchr(start, '\n');
        if (nl == NULL) break;
        start = nl + 1;
        lines--;
    }
    char line[200];
    snprintf(line, sizeof(line), "%ld %s %s\n", when, from, text);
    size_t keep = strlen(start);
    memmove(buf, start, keep + 1);
    strncat(buf, line, sizeof(buf) - keep - 1);
    if (writeFileAtomic(path, buf) != 0)
        return -1;
    touchInbox(from, to, 0, when);
    touchInbox(to, from, 1, when);
    return 0;
}

void pm_list(const char* name, char* out, int cap) {
    Convo c[MAX_CONVOS];
    int n = loadInbox(name, c);
    int len = 0;
    out[0] = '\0';
    for (int i = 0; i < n && len < cap - 32; i++)
        len += snprintf(out + len, cap - len, "%s%s,%d", i ? "|" : "", c[i].other, c[i].unread);
}

void pm_history(const char* name, const char* other, char* out, int cap) {
    char path[96];
    convoPath(name, other, path, sizeof(path));
    static char buf[PM_KEEP * 2 * 160];
    out[0] = '\0';
    int len = readFileInto(path, buf, sizeof(buf));
    if (len > 0) {
        /* take the newest lines that fit in one message */
        char* lines[PM_KEEP + 8];
        int n = 0;
        char* save = NULL;
        for (char* l = strtok_r(buf, "\n", &save); l && n < PM_KEEP + 8; l = strtok_r(NULL, "\n", &save))
            lines[n++] = l;
        int first = n, used = 0;
        while (first > 0) {
            int need = (int)strlen(lines[first - 1]) + 4;
            if (used + need > cap - 64)
                break;
            used += need;
            first--;
        }
        int o = 0;
        for (int i = first; i < n; i++) {
            long when;
            char from[16];
            int off = 0;
            if (sscanf(lines[i], "%ld %15s %n", &when, from, &off) < 2 || off == 0)
                continue;
            o += snprintf(out + o, cap - o, "%s%ld~%s~%s", o ? "|" : "", when, from, lines[i] + off);
        }
    }
    /* mark as read */
    Convo c[MAX_CONVOS];
    int n = loadInbox(name, c);
    for (int i = 0; i < n; i++) {
        if (strcmp(c[i].other, other) == 0 && c[i].unread) {
            c[i].unread = 0;
            saveInbox(name, c, n);
            break;
        }
    }
}
