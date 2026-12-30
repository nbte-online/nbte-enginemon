/* log_main.c - enginemon-log: records the chosen engine values to a CSV file.
 *
 * It only reads: the two requests it can build are 22 hi lo (ask() below) and, at the start and the end of a log, the
 * list of fault codes 19 02 0C (faults()); it has no way to clear them. Both go to the engine unit through the gateway.
 * It runs on its own, so an hour-long log goes on with the screen closed or the HMI restarted.
 *
 *   enginemon-log [--run DIR] [--conf FILE] [--logs DIR] [--gateway IP] [--port N] [--period MS]
 *
 * RUN (/dev/shmem/enginemon):
 *   log.run      exists while the log should run; the program ends within a second after it is gone
 *   log.mark     "Set marker": a number that grows; the next row gets it in the marker column
 *   log.status   key=value lines for the screen; log.values: key<TAB>value, the last row
 *   log.pid
 * It also stops by itself: 3 hours, 4 MB, a failed write (no room), 2 minutes without an answer (the car sleeps), 10
 * minutes with the engine off (each question keeps the car's network awake and the battery pays for it). */
#include "rcb_net.h"
#include "hsfz.h"
#include "em_log.h"
#include "em_files.h"

#define DME 0x12
#define MAX_S (3 * 3600)
#define MAX_BYTES (4 * 1024 * 1024)
#define SILENT_S 120
#define ENGINE_OFF_S 600
#define RETRY_ROWS 60                    /* a refused or silent value is asked again this often */

static char g_run[120] = "/dev/shmem/enginemon", g_conf[160] = "/var/opt/enginemon/log.conf", g_logs[120] = EMF_DIR;
static Hsfz g_h;
static uint8_t g_chosen[EML_MAX];
static char g_value[EML_MAX][16];
static int g_answer[EML_MAX];            /* 1 = value, 0 = refused, -1 = silent or odd, -2 = no identifier here */
static int g_missed[EML_MAX], g_family, g_unit_known;
static uint8_t g_index[3];
static char g_file[40], g_out[4096];
static int g_fd = -1;
static long g_bytes;
static unsigned long g_rows, g_marks;

#ifdef QNX_TARGET
#define EML_MONOTONIC 2
#define SIGPIPE 13
#define SIG_IGN ((qm_sighandler)1)
struct timespec { long tv_sec; long tv_nsec; };
int clock_gettime(int clock_id, struct timespec *ts);
#else
#define EML_MONOTONIC CLOCK_MONOTONIC
#endif
static long now_ms(void) {               /* the head unit's wall clock jumps by years after a start */
    static long base;
    struct timespec t;
    clock_gettime(EML_MONOTONIC, &t);
    if (!base) base = (long)t.tv_sec;
    return ((long)t.tv_sec - base) * 1000L + t.tv_nsec / 1000000L;
}

static int read_text(const char *path, char *buf, int cap) {
    int fd = open(path, O_RDONLY);
    int n = fd < 0 ? 0 : (int)read(fd, buf, (size_t)cap - 1);
    if (fd >= 0) close(fd);
    buf[n > 0 ? n : 0] = 0;
    return n > 0 ? n : 0;
}

static void write_run(const char *name, const char *text) {      /* one write: rename() does not work in /dev/shmem */
    char p[160];
    snprintf(p, sizeof p, "%s/%s", g_run, name);
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    write(fd, text, strlen(text));
    close(fd);
}

static int running(void) {
    char p[160];
    snprintf(p, sizeof p, "%s/log.run", g_run);
    return access(p, F_OK) == 0;
}

static int g_faults = -1;                      /* fault codes at the last reading, -1 = not read */

static void status(const char *state, const char *why, long ms) {
    char t[600];
    int asked = 0, refused = 0, silent = 0, none = 0;
    for (int i = 0; i < EML_COUNT; i++) {
        if (!g_chosen[i]) continue;
        asked++;
        refused += g_answer[i] == 0;
        silent += g_answer[i] == -1;
        none += g_answer[i] == -2;
    }
    snprintf(t, sizeof t, "state=%s\nwhy=%s\nfile=%s\nseconds=%ld\nrows=%lu\nmarks=%lu\nchosen=%d\n"
             "refused=%d\nsilent=%d\nunknown=%d\nfaults=%d\nunit=%s\n",
             state, why, g_file, ms / 1000, g_rows, g_marks, asked,
             refused, silent, none, g_faults,
             g_unit_known ? eml_family_name(g_family) : "-");
    write_run("log.status", t);
}

static void values(void) {
    int n = 0;
    g_out[0] = 0;
    for (int i = 0; i < EML_COUNT; i++) {
        if (!g_chosen[i]) continue;
        const char *v = g_answer[i] == 1 ? g_value[i] : g_answer[i] == 0 ? "refused"
                        : g_answer[i] == -2 ? "not known" : "no answer";
        n += snprintf(g_out + n, sizeof g_out - (size_t)n, "%s\t%s\n", EML_PARAMS[i].key, v);
    }
    write_run("log.values", g_out);
}

/* ReadDataByIdentifier */
static int ask(unsigned did, uint8_t *resp, int cap) {
    const uint8_t req[3] = {0x22, (uint8_t)(did >> 8), (uint8_t)did};
    return hsfz_request(&g_h, DME, req, 3, resp, cap);
}

static int put(const char *text) {
    const int n = (int)strlen(text);
    if (g_fd < 0 || write(g_fd, text, (size_t)n) != n) return -1;
    g_bytes += n;
    return 0;
}

/* The engine unit's stored and pending fault codes as comment lines: "# fault start: 1B0A08 2F" (code, status byte). */
static int faults(const char *when) {
    static const uint8_t req[3] = {0x19, 0x02, 0x0C};
    static uint8_t r[1024];
    char t[80];
    const int n = hsfz_request(&g_h, DME, req, 3, r, sizeof r);
    if (n < 3 || r[0] != 0x59 || r[1] != 0x02) {
        snprintf(t, sizeof t, "# faults at the %s: %s\n", when, n > 0 ? "refused" : "no answer");
        return put(t);
    }
    g_faults = (n - 3) / 4;
    snprintf(t, sizeof t, "# faults at the %s: %d%s\n", when, g_faults, (n - 3) % 4 ? " or more" : "");
    if (put(t)) return -1;
    for (int i = 3; i + 4 <= n; i += 4) {
        snprintf(t, sizeof t, "# fault %s: %02X%02X%02X %02X\n", when, r[i], r[i + 1], r[i + 2], r[i + 3]);
        if (put(t)) return -1;
    }
    return 0;
}

/* the car's clock -> "YYYY-MM-DD hh:mm:ss" (or a file name): days to a date without libc's time zone tables */
static void stamp(long t, int name, char *out, int cap) {
    unsigned long s = (unsigned long)t % 86400, z = (unsigned long)t / 86400 + 719468, era = z / 146097;
    unsigned long doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    unsigned long doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    unsigned long d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9, y = yoe + era * 400 + (m <= 2);
    snprintf(out, (size_t)cap,
             name ? "engine-%04lu%02lu%02lu-%02lu%02lu%02lu.csv" : "%04lu-%02lu-%02lu %02lu:%02lu:%02lu",
             y, m, d, s / 3600, s / 60 % 60, s % 60);
}

static int due(int i) { return g_answer[i] == 1 || g_missed[i] < 3 || g_rows % RETRY_ROWS == 0; }

/* One round of questions. Returns how many values came; raw replies go to `notes` when given. */
static int round_(char *notes, int cap) {
    int got = 0, len = 0, silent = 0;
    if (notes) notes[0] = 0;
    for (int i = 0; i < EML_COUNT && running(); i++) {
        const EmlSource *s = eml_source(i, g_family);
        uint8_t r[64];
        if (!g_chosen[i]) continue;
        if (!s) { g_answer[i] = -2; continue; }
        if (!due(i)) continue;
        int n = ask(s->did, r, sizeof r);
        g_answer[i] = n > 0 ? eml_decode(s, r, n, g_value[i], sizeof g_value[i]) : -1;
        if (g_answer[i] == 1) { got++; g_missed[i] = 0; }
        else g_missed[i]++;
        if (notes) {
            int k = snprintf(notes + len, (size_t)(cap - len), "# %s = 22 %04X ->", EML_PARAMS[i].key, s->did);
            for (int b = 0; b < n && b < 8; b++) k += snprintf(notes + len + k, (size_t)(cap - len - k), " %02X", r[b]);
            k += snprintf(notes + len + k, (size_t)(cap - len - k), n > 0 ? "\n" : " no answer\n");
            len += k;
            if (len > cap - 120) break;
        }
        if (n <= 0 && !got && ++silent == 2) break;          /* nobody there: do not wait for every value */
    }
    return got;
}

static int open_log(const char *notes) {
    char p[200], when[32];
    const long t = (long)time(0);
    mkdir(g_logs, 0755);
    emf_trim(g_logs);
    stamp(t, 1, g_file, sizeof g_file);
    snprintf(p, sizeof p, "%s/%s", g_logs, g_file);
    g_fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (g_fd < 0) return -1;
    stamp(t, 0, when, sizeof when);
    snprintf(g_out, sizeof g_out, "# Engine Monitor log, started %s (the car's clock)\n"
             "# engine unit: %s, index %02X%02X%02X\n"
             "# identifiers and scales come from public tables, not checked on every car\n%s",
             when, eml_family_name(g_family), g_index[0], g_index[1], g_index[2],
             g_family == EML_UNKNOWN
             ? "# this unit is not in the tables: it is read as MEVD17 and the numbers may be wrong\n" : "");
    if (put(g_out) || put(notes) || faults("start")) return -1;
    int n = snprintf(g_out, sizeof g_out, "seconds,marker");
    for (int i = 0; i < EML_COUNT; i++) {
        if (!g_chosen[i]) continue;
        const char *u = EML_PARAMS[i].unit;
        n += snprintf(g_out + n, sizeof g_out - (size_t)n, ",\"%s%s%s%s\"", EML_PARAMS[i].label,
                      u[0] ? " [" : "", u, u[0] ? "]" : "");
    }
    snprintf(g_out + n, sizeof g_out - (size_t)n, "\n");
    return put(g_out);
}

static int row(long ms, unsigned long mark) {
    int n = snprintf(g_out, sizeof g_out, "%ld.%ld,", ms / 1000, ms % 1000 / 100);
    if (mark) n += snprintf(g_out + n, sizeof g_out - (size_t)n, "%lu", mark);
    for (int i = 0; i < EML_COUNT; i++)
        if (g_chosen[i]) n += snprintf(g_out + n, sizeof g_out - (size_t)n, ",%s", g_answer[i] == 1 ? g_value[i] : "");
    snprintf(g_out + n, sizeof g_out - (size_t)n, "\n");
    if (put(g_out)) return -1;
    g_rows++;
    return 0;
}

static unsigned long mark_now(void) {
    char p[160], b[24];
    snprintf(p, sizeof p, "%s/log.mark", g_run);
    return read_text(p, b, sizeof b) ? (unsigned long)strtol(b, 0, 10) : 0;
}

static void find_unit(void) {
    uint8_t r[16];
    int n = ask(0xF150, r, sizeof r);
    if (n <= 0) return;                                      /* no answer: asked again before the next round */
    g_unit_known = 1;
    if (n == 6 && r[0] == 0x62 && r[1] == 0xF1 && r[2] == 0x50) {
        memcpy(g_index, r + 3, 3);
        g_family = eml_family(g_index);
    }
}

static const char *record(long period) {
    static char notes[EML_MAX * 64];
    long start = -1, seen = now_ms(), turning = seen, next = seen;
    unsigned long mark = mark_now();
    const int rpm = 0;                                       /* the first parameter, always recorded */
    status("connecting", "", 0);
    while (running()) {
        if (!g_unit_known) find_unit();
        if (g_unit_known && g_family == EML_OTHER) return "this engine unit is not supported";
        const int got = g_unit_known ? round_(start < 0 ? notes : 0, sizeof notes) : 0;
        const long now = now_ms();
        if (!running()) break;
        if (got) {
            seen = now;
            if (start < 0) {
                start = turning = now;
                if (open_log(notes)) return "cannot write the log";
            }
            if (g_answer[rpm] != 1 || strcmp(g_value[rpm], "0")) turning = now;
            const unsigned long m = mark_now();
            if (m != mark) g_marks++;
            if (row(now - start, m != mark ? g_marks : 0)) return "no room for the log";
            mark = m;
            values();
        }
        status(got ? "recording" : "connecting", got ? "" : g_h.state, start < 0 ? 0 : now - start);
        if (now - seen >= SILENT_S * 1000L) return "the car stopped answering";
        if (start >= 0 && now - turning >= ENGINE_OFF_S * 1000L) return "the engine is off";
        if (start >= 0 && now - start >= MAX_S * 1000L) return "3 hours reached";
        if (g_bytes >= MAX_BYTES) return "size limit reached";
        next = got ? next + period : now + 2000;
        if (next < now) next = now;
        while (running() && now_ms() < next) usleep(50000);
    }
    return "";
}

/* the head unit's network stacks: the default and every /X/dev/socket; the gateway is behind one of them */
static void find_stacks(Hsfz *h) {
    char socks[4][96];
    int n = 1;
    void *e;
    DIR *d = opendir("/");
    socks[0][0] = 0;
    while (d && n < 4 && (e = readdir(d))) {
        char p[160];
        const char *name = qm_dirent_name(e);
        if (name[0] == '.' || !strcmp(name, "dev") || !strcmp(name, "proc") || !strcmp(name, "net")
            || strlen(name) > 90) continue;
        snprintf(p, sizeof p, "/%.90s/dev/socket", name);
        if (access(p, F_OK) == 0) snprintf(socks[n++], 96, "/%.90s", name);
    }
    if (d) closedir(d);
    hsfz_set_stacks(h, socks, n);
}

/* the address the owner's other apps use (Plugins/<any>/gateway-ip.txt: "IP" or "IP:PORT"), else the usual one */
static void find_gateway(char *ip, int cap, unsigned *port) {
    static const char *const roots[] = {"/var/opt/hmi/data/ID5/Plugins", "/opt/hmi/ID5/data/rw/Plugins", 0};
    for (int r = 0; roots[r]; r++) {
        DIR *d = opendir(roots[r]);
        void *e;
        while (d && (e = readdir(d))) {
            char p[300], b[40];
            snprintf(p, sizeof p, "%s/%s/gateway-ip.txt", roots[r], qm_dirent_name(e));
            if (qm_dirent_name(e)[0] == '.' || !read_text(p, b, sizeof b)) continue;
            b[strcspn(b, " \t\r\n")] = 0;
            char *colon = strchr(b, ':');
            if (colon) *colon = 0;
            if (rcb_inet_addr(b) == 0xffffffffu) continue;
            snprintf(ip, (size_t)cap, "%s", b);
            if (colon) *port = (unsigned)strtol(colon + 1, 0, 10);
            closedir(d);
            return;
        }
        if (d) closedir(d);
    }
}

int main(int argc, char **argv) {
    char ip[32] = "", buf[1200], p[160];
    unsigned port = 6801;
    long period = 1000;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--run")) snprintf(g_run, sizeof g_run, "%s", argv[i + 1]);
        else if (!strcmp(argv[i], "--conf")) snprintf(g_conf, sizeof g_conf, "%s", argv[i + 1]);
        else if (!strcmp(argv[i], "--logs")) snprintf(g_logs, sizeof g_logs, "%s", argv[i + 1]);
        else if (!strcmp(argv[i], "--gateway")) snprintf(ip, sizeof ip, "%s", argv[i + 1]);
        else if (!strcmp(argv[i], "--port")) port = (unsigned)strtol(argv[i + 1], 0, 10);
        else if (!strcmp(argv[i], "--period")) period = strtol(argv[i + 1], 0, 10);
    }
    signal(SIGPIPE, SIG_IGN);
    snprintf(p, sizeof p, "%s/log.pid", g_run);
    int pid = read_text(p, buf, sizeof buf) ? (int)strtol(buf, 0, 10) : 0;
    if (pid > 0 && pid != (int)getpid() && kill(pid, 0) == 0) return 1;       /* one at a time */
    snprintf(buf, sizeof buf, "%d\n", (int)getpid());
    write_run("log.pid", buf);
    read_text(g_conf, buf, sizeof buf);
    if (!eml_parse(buf, g_chosen)) eml_choose_kit(g_chosen);
    g_chosen[0] = 1;
    if (!ip[0]) { snprintf(ip, sizeof ip, "169.254.199.120"); find_gateway(ip, sizeof ip, &port); }
    hsfz_init(&g_h, ip, port, 0xF4);
    find_stacks(&g_h);
    const long t0 = now_ms();
    const char *why = record(period);
    if (g_rows && g_answer[0] == 1) faults("end");           /* the engine unit still answers */
    if (g_fd >= 0 && why[0]) { snprintf(buf, sizeof buf, "# stopped: %s\n", why); put(buf); }
    hsfz_close(&g_h);
    if (g_fd >= 0) { fsync(g_fd); close(g_fd); }
    if (g_rows == 0 && !why[0]) why = "stopped before the first answer";
    status("stopped", why, g_rows ? now_ms() - t0 : 0);
    snprintf(p, sizeof p, "%s/log.run", g_run);
    unlink(p);
    snprintf(p, sizeof p, "%s/log.pid", g_run);
    unlink(p);
    return 0;
}
