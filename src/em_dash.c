/* em_dash.c - Engine Monitor's full-screen view (see em_dash.h). Sizes are for 476 lines and scaled to the canvas. */
#include "em_dash.h"
#include "em_core.h"
#include "nbte_theme.h"

#define WHITE NBTE_RGB(236, 238, 240)
#define DIM NBTE_RGB(120, 130, 142)
#define FAINT NBTE_RGB(52, 58, 66)
#define TRACK NBTE_RGB(36, 41, 48)
#define TILE NBTE_RGB(16, 19, 24)
#define ACCENT nbte_theme_accent(NBTE_RGB(255, 140, 20))
#define BLUE NBTE_RGB(70, 150, 235)
#define RED NBTE_RGB(220, 46, 34)
#define RED_TRACK NBTE_RGB(86, 26, 22)

#define A0 1350                 /* 0 rpm at 7:30, deci-degrees clockwise from 3 o'clock */
#define SWEEP 2700
#define RED_RPM 6000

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

void em_dash_parse(const char *text, struct em_dash *d)
{
    em_panel_parse(text, &d->v);
    int t = em_panel_tenths(text, "sensors.temperatureExterior", 0);
    d->outside = t == EM_NONE ? EM_NONE : t / 10;
    d->battery_dv = em_panel_tenths(text, "sensors.battery", 0);
    t = em_panel_tenths(text, "engine.torque", 0);
    d->torque = t == EM_NONE ? EM_NONE : t / 10;
    d->consumption_dl = em_panel_tenths(text, "engine.consumption", 0);
}

int em_dash_page(const char *text)
{
    const char *p = strstr(text, "page ");
    int n = p && p[5] >= '0' && p[5] <= '9' ? p[5] - '0' : 0;
    return n < EM_DASH_PAGES ? n : 0;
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

static void tile(NbteCanvas *c, NbteFont *f, int x, int y, int w, int h, const char *caption, const char *value)
{
    nbte_fill_round_rect(c, x, y, w, h, scaled(c, 14), TILE);
    text(c, f, x + scaled(c, 24), y + scaled(c, 44), caption, scaled(c, 26), DIM, LEFT);
    text(c, f, x + w / 2, y + h - scaled(c, 36), value, scaled(c, 64), WHITE, CENTER);
}

static void page_engine(NbteCanvas *c, NbteFont *f, const struct em_dash *d)
{
    char s[6][24];
    static const char *const caption[6] = {"Coolant", "Oil", "Outside", "Battery", "Torque", "Consumption"};
    fmt_int(s[0], sizeof s[0], d->v.coolant, "\xc2\xb0" "C");
    fmt_int(s[1], sizeof s[1], d->v.oil, "\xc2\xb0" "C");
    fmt_int(s[2], sizeof s[2], d->outside, "\xc2\xb0" "C");
    fmt_tenths(s[3], sizeof s[3], d->battery_dv, " V");
    fmt_int(s[4], sizeof s[4], d->torque, " Nm");
    fmt_tenths(s[5], sizeof s[5], d->consumption_dl, " l/100");
    int gap = scaled(c, 20), x0 = scaled(c, 40), y0 = scaled(c, 28);
    int w = (c->w - 2 * x0 - 2 * gap) / 3, h = (c->h - y0 - scaled(c, 56) - gap) / 2;
    for (int i = 0; i < 6; i++)
        tile(c, f, x0 + (i % 3) * (w + gap), y0 + (i / 3) * (h + gap), w, h, caption[i], s[i]);
}

void em_dash_draw(NbteCanvas *c, NbteFont *font, const struct em_dash *d)
{
    nbte_clear(c, NBTE_RGB(0, 0, 0));
    if (d->page == 1)
        page_engine(c, font, d);
    else
        page_drive(c, font, d);
    int r = scaled(c, 5), cx = c->w / 2 - (EM_DASH_PAGES - 1) * scaled(c, 12), y = c->h - scaled(c, 18);
    for (int i = 0; i < EM_DASH_PAGES; i++)
        nbte_disc(c, cx + i * scaled(c, 24), y, r, i == d->page ? ACCENT : FAINT);
}
