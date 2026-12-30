/* panel_main.c - enginemon-panel: draws Engine Monitor's right-hand panel into a QNX Screen window.
 *
 *   enginemon-panel [SURFACE [X Y]]     default surface 514 (0x202, wal3d 0x602 on the map screen's layer 0x600)
 *
 * The plugin starts it when its map screen is shown and removes /dev/shmem/enginemon/panel when the screen is left;
 * the program ends within 250 ms after that, so nothing draws while the screen is not on. It reads
 * /dev/shmem/enginemon/values (written by the plugin at most twice a second) and draws only when the text changed:
 * at most 4 frames a second, usually far fewer. Integer maths only (the unit's libc has no soft float).
 */
#include "qnxmini.h"
#include "nbte_screen.h"
#include "em_panel.h"

#define DIR "/dev/shmem/enginemon"
#define RUN_FILE DIR "/panel"
#define VALUES_FILE DIR "/values"
#define PID_FILE DIR "/panel.pid"

static int to_int(const char *s, int fallback)
{
    int v = 0, any = 0;
    for (; *s >= '0' && *s <= '9'; s++)
        v = v * 10 + (*s - '0'), any = 1;
    return any ? v : fallback;
}

/* The values file into BUF (nul-terminated); its length, or -1. */
static int read_values(char *buf, int cap)
{
    int fd = open(VALUES_FILE, O_RDONLY), n = -1;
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

int main(int argc, char **argv)
{
    int surface = argc > 1 ? to_int(argv[1], 514) : 514;
    int x = argc > 3 ? to_int(argv[2], 900) : 900, y = argc > 3 ? to_int(argv[3], 0) : 0;
    static char text[4096], last[4096];
    NbteScreen s;
    struct em_panel p;
    if (nbte_screen_open_as(&s, EM_PANEL_SIZE, EM_PANEL_SIZE, x, y, surface))
        return 1;
    write_pid();
    last[0] = 1;                                        /* never equal to a read text: the first frame is drawn */
    while (access(RUN_FILE, F_OK) == 0) {
        read_values(text, sizeof text);
        if (strcmp(text, last)) {
            memcpy(last, text, sizeof last);
            em_panel_parse(text, &p);
            em_panel_draw(&s.canvas, &p);
            nbte_screen_present(&s);
        }
        usleep(250000);
    }
    unlink(PID_FILE);
    return 0;
}
