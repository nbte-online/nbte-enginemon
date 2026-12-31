/* em_dash.c - Engine Monitor's full-screen view (see em_dash.h). Sizes are for 476 lines and scaled to the canvas. */
#include "em_dash.h"
#include "em_core.h"
#include "nbte_theme.h"

#define WHITE NBTE_RGB(236, 238, 240)
#define DIM NBTE_RGB(120, 130, 142)
#define FAINT NBTE_RGB(52, 58, 66)
#define TRACK NBTE_RGB(36, 41, 48)
#define TILE NBTE_RGB(16, 19, 24)
#define FOCUS NBTE_RGB(34, 38, 45)
#define ACCENT nbte_theme_accent(NBTE_RGB(255, 140, 20))
#define BLUE NBTE_RGB(70, 150, 235)
#define RED NBTE_RGB(220, 46, 34)
#define RED_TRACK NBTE_RGB(86, 26, 22)

#define A0 1350                 /* 0 rpm at 7:30, deci-degrees clockwise from 3 o'clock */
#define SWEEP 2700
#define RED_RPM 6000
#define STRIP 48                /* the lines at the bottom that hold the names of the pages */

enum { LEFT, CENTER, RIGHT };

static int scaled(const NbteCanvas *c, int v) { return v * c->h / 476; }

/* Text with its baseline at Y; the unit's font when there is one, else the bitmap font about as large. */
static void text(NbteCanvas *c, NbteFont *f, int x, int y, const char *s, int size, NbteColor color, int align)
{
    int scale = size / 9 > 0 ? size / 9 : 1;
    int w = f ? nbte_ttf_width(f, s, size) : nbte_text_width(s, scale);
    x -= align == CENTER ? w / 2 : align == RIGHT ? w : 0;
    if (f)
        nbte_ttf_text(c, f, x, y, s, size, color);
    else
        nbte_text(c, x, y - 7 * scale, s, scale, color);
}

static void fmt_int(char *out, size_t cap, int v, const char *unit)
{
    if (v == EM_NONE)
        snprintf(out, cap, "--");
    else
        snprintf(out, cap, "%d%s", v, unit);
}

static void fmt_tenths(char *out, size_t cap, int v, const char *unit)
{
    if (v == EM_NONE)
        snprintf(out, cap, "--");
    else
        snprintf(out, cap, "%s%d.%d%s", v < 0 ? "-" : "", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10, unit);
}

/* FROM up to END (a line never goes past its newline) into OUT; returns where it stopped. */
static const char *line_part(const char *from, char end, char *out, size_t cap)
{
    size_t n = 0;
    for (; *from && *from != '\n' && *from != end; from++)
        if (n + 1 < cap)
            out[n++] = *from;
    out[n] = 0;
    return from;
}

void em_dash_parse(const char *text, struct em_dash *d)
{
    em_panel_parse(text, &d->v);
    int t = em_panel_tenths(text, "sensors.temperatureExterior", 0);
    d->outside = t == EM_NONE ? EM_NONE : t / 10;
    d->battery_dv = em_panel_tenths(text, "sensors.battery", 0);
    t = em_panel_tenths(text, "engine.torque", 0);
    d->torque = t == EM_NONE ? EM_NONE : t / 10;
    d->consumption_dl = em_panel_tenths(text, "engine.consumption", 0);
    snprintf(d->status, sizeof d->status, "--");
    const char *status = strstr(text, "engine.status\t");
    for (int i = 0; status && i < EM_ITEM_COUNT; i++)
        if (!strcmp(EM_ITEMS[i].cds, "engine.status")) {
            char json[160];
            line_part(status + 14, '\n', json, sizeof json);
            em_format(i, json, d->status, sizeof d->status);
        }
}

static int number_after(const char *text, const char *word, int none)
{
    const char *p = strstr(text, word);
    int n = 0;
    if (!p || p[strlen(word)] < '0' || p[strlen(word)] > '9')
        return none;
    for (p += strlen(word); *p >= '0' && *p <= '9' && n < 1000; p++)
        n = n * 10 + (*p - '0');
    return n;
}

void em_dash_where(const char *text, struct em_dash *d)
{
    d->page = number_after(text, "page ", 0);
    if (d->page >= EM_DASH_PAGES)
        d->page = 0;
    d->row = number_after(text, "row ", -1);
    d->recording = number_after(text, "rec ", 0);
}

static int rpm_angle(int rpm)
{
    rpm = rpm < 0 ? 0 : rpm > EM_MAX_RPM ? EM_MAX_RPM : rpm;
    return A0 + (int)((long)SWEEP * rpm / EM_MAX_RPM);
}

/* The rpm dial at CX, CY with radius R: track, red zone, ticks, the lit arc, the gear and the rpm in the middle. */
static void dial(NbteCanvas *c, NbteFont *f, int cx, int cy, int r, const struct em_panel *v)
{
    int band = scaled(c, 14);
    char s[24];
    nbte_arc(c, cx, cy, r, r - band, A0, rpm_angle(RED_RPM), TRACK);
    nbte_arc(c, cx, cy, r, r - band, rpm_angle(RED_RPM), A0 + SWEEP, RED_TRACK);
    for (int k = 0; k <= EM_MAX_RPM / 1000; k++) {
        int a = rpm_angle(k * 1000), sn, cs, rl = r - band - scaled(c, 34);
        NbteColor col = k * 1000 >= RED_RPM ? RED : DIM;
        nbte_needle(c, cx, cy, r - band - scaled(c, 14), r - band - scaled(c, 2), a, scaled(c, 4), col);
        nbte_sincos(a, &sn, &cs);
        snprintf(s, sizeof s, "%d", k);
        text(c, f, cx + (rl * cs >> 14), cy + (rl * sn >> 14) + scaled(c, 9), s, scaled(c, 26), col, CENTER);
    }
    if (v->rpm != EM_NONE && v->rpm > 0)
        nbte_arc(c, cx, cy, r, r - band, A0, rpm_angle(v->rpm), v->rpm >= RED_RPM ? RED : ACCENT);
    if (v->gear == EM_NONE)
        snprintf(s, sizeof s, "--");
    else
        em_gear_name(v->gear, s, sizeof s);
    text(c, f, cx, cy + scaled(c, 34), s, scaled(c, 120), WHITE, CENTER);
    fmt_int(s, sizeof s, v->rpm, " rpm");
    text(c, f, cx, cy + scaled(c, 100), s, scaled(c, 30), DIM, CENTER);
}

/* One readout of the right column: caption, value and a bar of LEVEL out of FULL (no bar when FULL is 0). */
static void readout(NbteCanvas *c, NbteFont *f, int x, int y, int w, const char *caption, const char *value,
                    int level, int full, NbteColor bar)
{
    text(c, f, x, y, caption, scaled(c, 24), DIM, LEFT);
    text(c, f, x + w, y + scaled(c, 6), value, scaled(c, 48), WHITE, RIGHT);
    if (!full)
        return;
    int h = scaled(c, 6);
    int lit = level == EM_NONE || level <= 0 ? 0 : level >= full ? w : (int)((long)w * level / full);
    nbte_fill_round_rect(c, x, y + scaled(c, 22), w, h, h / 2, TRACK);
    if (lit)
        nbte_fill_round_rect(c, x, y + scaled(c, 22), lit, h, h / 2, bar);
}

static void page_drive(NbteCanvas *c, NbteFont *f, const struct em_dash *d)
{
    char s[24];
    int r = c->h * 41 / 100, cx = c->w * 19 / 100, cy = c->h / 2 + scaled(c, 6);
    dial(c, f, cx, cy, r, &d->v);
    fmt_int(s, sizeof s, d->v.kph, "");
    text(c, f, c->w * 50 / 100, cy + scaled(c, 40), s, scaled(c, 190), WHITE, CENTER);
    text(c, f, c->w * 50 / 100, cy + scaled(c, 100), "km/h", scaled(c, 30), DIM, CENTER);
    int x = c->w * 70 / 100, w = c->w - x - scaled(c, 56), y = scaled(c, 92), step = scaled(c, 122);
    nbte_fill_rect(c, x - scaled(c, 44), scaled(c, 40), 2, c->h - scaled(c, 100), FAINT);
    int t = d->v.coolant;
    fmt_int(s, sizeof s, t, "\xc2\xb0" "C");
    readout(c, f, x, y, w, "Coolant", s, t == EM_NONE ? t : t - 40, 90, t != EM_NONE && t < 70 ? BLUE : ACCENT);
    t = d->v.oil;
    fmt_int(s, sizeof s, t, "\xc2\xb0" "C");
    readout(c, f, x, y + step, w, "Oil", s, t == EM_NONE ? t : t - 40, 100, t != EM_NONE && t < 80 ? BLUE : ACCENT);
    fmt_int(s, sizeof s, d->v.fuel_l, " l");
    readout(c, f, x, y + 2 * step, w, "Fuel", s, d->v.fuel_l, 70, WHITE);
    if (d->v.range_km != EM_NONE) {
        snprintf(s, sizeof s, "range %d km", d->v.range_km);
        text(c, f, x, y + 2 * step + scaled(c, 60), s, scaled(c, 24), DIM, LEFT);
    }
}

static int width(NbteFont *f, const char *s, int size)
{
    return f ? nbte_ttf_width(f, s, size) : nbte_text_width(s, size / 9 > 0 ? size / 9 : 1);
}

/* Text made smaller until it is at most W wide. */
static void fitted(NbteCanvas *c, NbteFont *f, int x, int y, const char *s, int size, int w, NbteColor color, int align)
{
    while (size > scaled(c, 18) && width(f, s, size) > w)
        size -= 2;
    text(c, f, x, y, s, size, color, align);
}

static void tile(NbteCanvas *c, NbteFont *f, int x, int y, int w, int h, const char *caption, const char *value)
{
    nbte_fill_round_rect(c, x, y, w, h, scaled(c, 14), TILE);
    text(c, f, x + scaled(c, 24), y + scaled(c, 44), caption, scaled(c, 26), DIM, LEFT);
    fitted(c, f, x + w / 2, y + h - scaled(c, 40), value, scaled(c, 56), w - scaled(c, 32), WHITE, CENTER);
}

static void page_engine(NbteCanvas *c, NbteFont *f, const struct em_dash *d)
{
    char s[8][48];
    static const char *const caption[8] = {"Coolant", "Oil", "Outside", "Battery",
                                           "Torque", "Consumption", "Range", "Engine status"};
    fmt_int(s[0], sizeof s[0], d->v.coolant, "\xc2\xb0" "C");
    fmt_int(s[1], sizeof s[1], d->v.oil, "\xc2\xb0" "C");
    fmt_int(s[2], sizeof s[2], d->outside, "\xc2\xb0" "C");
    fmt_tenths(s[3], sizeof s[3], d->battery_dv, " V");
    fmt_int(s[4], sizeof s[4], d->torque, " Nm");
    fmt_tenths(s[5], sizeof s[5], d->consumption_dl, " l/100");
    fmt_int(s[6], sizeof s[6], d->v.range_km, " km");
    snprintf(s[7], sizeof s[7], "%s", d->status);
    int gap = scaled(c, 20), x0 = scaled(c, 40), y0 = scaled(c, 28);
    int w = (c->w - 2 * x0 - 3 * gap) / 4, h = (c->h - y0 - scaled(c, STRIP + 16) - gap) / 2;
    for (int i = 0; i < 8; i++)
        tile(c, f, x0 + (i % 4) * (w + gap), y0 + (i / 4) * (h + gap), w, h, caption[i], s[i]);
}

/* Row I of the log (0: the first action) into NAME and VALUE; 0 when there is no such row. */
static int log_row(const char *log, int i, char *name, size_t name_cap, char *value, size_t value_cap)
{
    for (i++; log && i > 0; i--) {                      /* line 0 is the status line */
        log = strchr(log, '\n');
        log = log ? log + 1 : 0;
    }
    if (!log || !*log)
        return 0;
    log = line_part(log, '\t', name, name_cap);
    line_part(*log == '\t' ? log + 1 : log, '\n', value, value_cap);
    return 1;
}

static void focus_box(NbteCanvas *c, int x, int y, int w, int h)
{
    nbte_fill_round_rect(c, x, y, w, h, scaled(c, 10), ACCENT);
    nbte_fill_round_rect(c, x + 2, y + 2, w - 4, h - 4, scaled(c, 9), FOCUS);
}

static void tick(NbteCanvas *c, int x, int y, int size, int on)
{
    nbte_fill_round_rect(c, x, y, size, size, size / 5, on ? ACCENT : FAINT);
    if (!on) {
        nbte_fill_round_rect(c, x + 2, y + 2, size - 4, size - 4, size / 6, NBTE_RGB(0, 0, 0));
        return;
    }
    int line = size / 8 > 1 ? size / 8 : 2, px = x + size * 42 / 100, py = y + size * 72 / 100;
    nbte_line(c, x + size * 22 / 100, y + size * 52 / 100, px, py, line, NBTE_RGB(0, 0, 0));
    nbte_line(c, px, py, x + size * 78 / 100, y + size * 30 / 100, line, NBTE_RGB(0, 0, 0));
}

/* The log: the actions on the left, a window of the values on the right that follows the focused one. */
static void page_log(NbteCanvas *c, NbteFont *f, const struct em_dash *d)
{
    char name[64], value[64];
    int top = scaled(c, 20), bottom = c->h - scaled(c, STRIP + 8), x = scaled(c, 40), w = c->w * 36 / 100;
    int h = (bottom - top) / EM_DASH_ACTIONS;
    for (int i = 0; i < EM_DASH_ACTIONS; i++) {
        if (!log_row(d->log, i, name, sizeof name, value, sizeof value))
            return;
        int y = top + i * h, tx = x + scaled(c, 24);
        if (i == d->row)
            focus_box(c, x, y, w, h - scaled(c, 6));
        if (i == 0) {
            int r = scaled(c, 11), cy = y + scaled(c, 34);
            if (d->recording)
                nbte_fill_rect(c, tx, cy - r, 2 * r, 2 * r, RED);
            else
                nbte_disc(c, tx + r, cy, r, RED);
            tx += 3 * r;
        }
        fitted(c, f, tx, y + scaled(c, 44), name, scaled(c, 32), x + w - tx - scaled(c, 16), WHITE, LEFT);
        fitted(c, f, x + scaled(c, 24), y + scaled(c, 78), value, scaled(c, 24), w - scaled(c, 40), DIM, LEFT);
    }
    int rows = 0, visible = 9, focused = d->row - EM_DASH_ACTIONS;
    while (log_row(d->log, EM_DASH_ACTIONS + rows, name, sizeof name, value, sizeof value))
        rows++;
    int first = focused - visible / 2;
    first = first > rows - visible ? rows - visible : first;
    first = first < 0 ? 0 : first;
    x += w + scaled(c, 40);
    w = c->w - x - scaled(c, 56);
    h = (bottom - top) / visible;
    nbte_fill_rect(c, x - scaled(c, 20), top, 2, bottom - top, FAINT);
    for (int i = first; i < rows && i < first + visible; i++) {
        int y = top + (i - first) * h, box = scaled(c, 26), base = y + h / 2 + scaled(c, 9);
        log_row(d->log, EM_DASH_ACTIONS + i, name, sizeof name, value, sizeof value);
        int on = !strncmp(name, "[x] ", 4);
        const char *label = on ? name + 4 : !strncmp(name, "[  ] ", 5) ? name + 5 : name;
        if (i == focused)
            focus_box(c, x, y, w, h);
        tick(c, x + scaled(c, 14), y + (h - box) / 2, box, on);
        fitted(c, f, x + scaled(c, 56), base, label, scaled(c, 27), w * 64 / 100, on ? WHITE : DIM, LEFT);
        fitted(c, f, x + w - scaled(c, 16), base, value, scaled(c, 27), w * 24 / 100, WHITE, RIGHT);
    }
    if (rows > visible) {
        int bar = (bottom - top) * visible / rows, y = top + (bottom - top - bar) * first / (rows - visible);
        nbte_fill_round_rect(c, x + w + scaled(c, 14), top, scaled(c, 6), bottom - top, scaled(c, 3), TRACK);
        nbte_fill_round_rect(c, x + w + scaled(c, 14), y, scaled(c, 6), bar, scaled(c, 3), DIM);
    }
}

static void page_list(NbteCanvas *c, NbteFont *f)
{
    int cy = (c->h - scaled(c, STRIP)) / 2;
    text(c, f, c->w / 2, cy, "Back to the iDrive list", scaled(c, 56), WHITE, CENTER);
    text(c, f, c->w / 2, cy + scaled(c, 52), "Press the controller. Engine Monitor will open as a list from now on.",
         scaled(c, 27), DIM, CENTER);
}

/* The names of the pages along the bottom; a red dot at the log's while it records. */
static void strip(NbteCanvas *c, NbteFont *f, const struct em_dash *d)
{
    static const char *const name[EM_DASH_PAGES] = {"Drive", "Engine", "Record a log", "iDrive list"};
    int w = scaled(c, 230), x = c->w / 2 - w * EM_DASH_PAGES / 2, y = c->h - scaled(c, 16), size = scaled(c, 25);
    for (int i = 0; i < EM_DASH_PAGES; i++, x += w) {
        text(c, f, x + w / 2, y, name[i], size, i == d->page ? WHITE : DIM, CENTER);
        if (i == d->page)
            nbte_fill_rect(c, x + scaled(c, 30), c->h - scaled(c, STRIP), w - scaled(c, 60), scaled(c, 3), ACCENT);
        if (i == EM_PAGE_LOG && d->recording)
            nbte_disc(c, x + scaled(c, 18), y - scaled(c, 8), scaled(c, 7), RED);
    }
}

void em_dash_draw(NbteCanvas *c, NbteFont *font, const struct em_dash *d)
{
    nbte_clear(c, NBTE_RGB(0, 0, 0));
    if (d->page == EM_PAGE_ENGINE)
        page_engine(c, font, d);
    else if (d->page == EM_PAGE_LOG)
        page_log(c, font, d);
    else if (d->page == EM_PAGE_LIST)
        page_list(c, font);
    else
        page_drive(c, font, d);
    if (d->page == EM_PAGE_LOG && d->row >= 0) {
        char line[128];
        line_part(d->log ? d->log : "", '\n', line, sizeof line);
        text(c, font, scaled(c, 64), c->h - scaled(c, 16), line, scaled(c, 25), DIM, LEFT);
    } else {
        strip(c, font, d);
    }
}
