/* em_files.c - see em_files.h */
#include "qnxmini.h"
#include "em_files.h"

/* engine-YYYYMMDD-hhmmss.csv: nothing else is ever counted, moved or removed */
int emf_name_ok(const char *n) {
    static const char shape[] = "engine-dddddddd-dddddd.csv";
    if (strlen(n) != sizeof shape - 1) return 0;
    for (int i = 0; shape[i]; i++) if (shape[i] == 'd' && i > 6 ? n[i] < '0' || n[i] > '9' : n[i] != shape[i]) return 0;
    return 1;
}

static int each(const char *dir, const char *active, const char *move_to, char *oldest) {
    void *e;
    int n = 0;
    DIR *d = opendir(dir);
    if (oldest) oldest[0] = 0;
    if (!d) return 0;
    while ((e = readdir(d))) {
        const char *name = qm_dirent_name(e);
        if (!emf_name_ok(name) || !strcmp(name, active)) continue;
        if (oldest && (!oldest[0] || strcmp(name, oldest) < 0)) memcpy(oldest, name, strlen(name) + 1);
        if (move_to) {
            char from[200], to[200];
            snprintf(from, sizeof from, "%s/%s", dir, name);
            snprintf(to, sizeof to, "%s/%s", move_to, name);
            if (rename(from, to) != 0) continue;
        }
        n++;
    }
    closedir(d);
    return n;
}

static void sub(char *out, size_t cap, const char *dir, const char *name) { snprintf(out, cap, "%s/%s", dir, name); }

void emf_count(const char *dir, const char *active, EmfCount *c) {
    char p[160];
    c->fresh = each(dir, active, 0, 0);
    sub(p, sizeof p, dir, "send");
    c->waiting = each(p, "", 0, 0);
    sub(p, sizeof p, dir, "sent");
    c->sent = each(p, "", 0, 0);
}

int emf_send(const char *dir, const char *active) {
    char p[160];
    sub(p, sizeof p, dir, "send");
    mkdir(p, 0755);
    return each(dir, active, p, 0);
}

static void keep(const char *dir, int most) {
    char name[64], p[240];
    while (each(dir, "", 0, name) > most) {
        snprintf(p, sizeof p, "%s/%s", dir, name);
        if (unlink(p) != 0) return;
    }
}

void emf_trim(const char *dir) {
    char p[160];
    keep(dir, EMF_KEEP_NEW - 1);             /* room for the one about to start */
    sub(p, sizeof p, dir, "sent");
    keep(p, EMF_KEEP_SENT);
}
