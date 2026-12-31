/* view_main.c - enginemon-view: Engine Monitor's full-screen dashboard below the HMI's title bar (NBT-218).
 *
 *   enginemon-view          started by the plugin when the dashboard screen is shown; any other start ends at once
 *
 * The HMI keeps its title bar ("Engine Monitor", home, the clock); this window covers the rest of the screen and
 * only while the dashboard state has the focus (nbte_appview: the run file /dev/shmem/enginemon/view). A popup or
 * a notification hides it at once, leaving the state ends the program within 100 ms. It reads what the plugin
 * writes, the values (/dev/shmem/enginemon/values), where the knob is (page) and the log screen's rows (log.rows),
 * and draws only when one of them changed. Text uses the unit's own UI font, read at run time; integer maths only.
 */
#include "qnxmini.h"
#include "nbte_appview.h"
#include "em_dash.h"

#define DIR "/dev/shmem/enginemon"
#define RUN_FILE DIR "/view"
#define VALUES_FILE DIR "/values"
#define PAGE_FILE DIR "/page"
#define ROWS_FILE DIR "/log.rows"
#define PID_FILE DIR "/view.pid"
#define CACHE_SIZE (1 << 20)

static const char *const FONTS[] = {"/opt/hmi/ID5/data/ro/common/font/BMWTARG.ttf",
                                    "/fs/sda0/opt/hmi/ID5/data/ro/common/font/BMWTARG.ttf"};

/* The file into BUF (nul-terminated); its length, or -1. */
static int read_file(const char *path, char *buf, int cap)
{
    int fd = open(path, O_RDONLY), n = -1;
    if (fd >= 0) {
        n = (int)read(fd, buf, cap - 1);
        close(fd);
    }
    buf[n > 0 ? n : 0] = 0;
    return n;
}

static void write_pid(void)
{
    char line[16];
    int n = snprintf(line, sizeof line, "%d\n", getpid());
    int fd = open(PID_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write(fd, line, n);
        close(fd);
    }
}

/* The process of the pid file, 0 when it does not run. */
static int running_pid(void)
{
    char line[16];
    if (read_file(PID_FILE, line, sizeof line) <= 0)
        return 0;
    int pid = (int)strtol(line, 0, 10);
    return pid > 0 && kill(pid, 0) == 0 ? pid : 0;
}

/* The unit's UI font into FONT; 0, or -1 when none could be read (the bitmap font is used then). */
static int load_font(NbteFont *font)
{
    for (unsigned i = 0; i < sizeof FONTS / sizeof FONTS[0]; i++) {
        int fd = open(FONTS[i], O_RDONLY);
        if (fd < 0)
            continue;
        off_t len = lseek(fd, 0, 2);
        lseek(fd, 0, 0);
        uint8_t *data = len > 0 ? malloc((size_t)len) : 0, *cache = malloc(CACHE_SIZE);
        int n = 0, r;
        while (data && n < len && (r = (int)read(fd, data + n, (size_t)(len - n))) > 0)
            n += r;
        close(fd);
        if (data && cache && n == len && nbte_ttf_init(font, data, (uint32_t)len, cache, CACHE_SIZE) == 0)
            return 0;
        free(data);
        free(cache);
    }
    return -1;
}

int main(int argc, char **argv)
{
    static NbteAppView view;
    static NbteFont font;
    static char text[4096], last[4096], page[48], last_page[48], rows[6144], last_rows[6144];
    static struct em_dash dash;
    if (nbte_overlay_guard_main(argc, argv))
        return 0;
    if (argc > 1)                                       /* "stop" from the installer and the like: nothing to do */
        return 0;
    /* the pid is there before the window opens (seconds on a busy unit): the plugin does not start a second program */
    if (running_pid())
        return 0;
    write_pid();
    if (nbte_appview_open(&view, RUN_FILE, NBTE_OVERLAY_SURFACE, NBTE_APPVIEW_TOP, argv[0]))
        return 1;
    NbteFont *fp = load_font(&font) == 0 ? &font : 0;
    int drawn = 0;
    while (nbte_appview_poll(&view) >= 0) {
        read_file(VALUES_FILE, text, sizeof text);
        /* the plugin empties a file before it writes it: nothing read means the last text still holds */
        if (read_file(PAGE_FILE, page, sizeof page) <= 0)
            memcpy(page, last_page, sizeof page);
        if (read_file(ROWS_FILE, rows, sizeof rows) <= 0)
            memcpy(rows, last_rows, sizeof rows);
        if (!drawn || strcmp(text, last) || strcmp(page, last_page) || strcmp(rows, last_rows)) {
            drawn = 1;
            memcpy(last, text, sizeof last);
            memcpy(last_page, page, sizeof last_page);
            memcpy(last_rows, rows, sizeof last_rows);
            em_dash_parse(text, &dash);
            em_dash_where(page, &dash);
            dash.log = rows;
            em_dash_draw(&view.screen.canvas, fp, &dash);
            nbte_screen_present(&view.screen);
        }
        usleep(100000);
    }
    nbte_appview_close(&view);
    if (running_pid() == getpid())
        unlink(PID_FILE);
    return 0;
}
