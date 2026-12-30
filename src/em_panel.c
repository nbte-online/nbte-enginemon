/* em_panel.c - Engine Monitor's right-hand panel (see em_panel.h). */
#include "em_panel.h"
#include "em_core.h"
#include "nbte_theme.h"

#define WHITE NBTE_RGB(236, 238, 240)
#define DIM NBTE_RGB(118, 128, 138)
#define TRACK NBTE_RGB(44, 50, 58)
#define ACCENT nbte_theme_accent(NBTE_RGB(255, 140, 20))
#define RED NBTE_RGB(220, 46, 34)
#define RED_TRACK NBTE_RGB(92, 26, 22)

#define CX 270
#define CY 236
#define R_OUT 214
#define R_IN 198
#define A0 1350                 /* 0 rpm at 7:30, deci-degrees clockwise from 3 o'clock */
#define SWEEP 2700              /* to 4:30 */
#define RED_RPM 6000

/* One "property<TAB>json" line of TEXT for property NAME, copied into LINE; 0 when absent. */
static int find_line(const char *text, const char *name, char *line, size_t cap)
{
    size_t n = strlen(name);
    for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : 0) {
        if (strncmp(p, name, n) || p[n] != '\t')
            continue;
        const char *json = p + n + 1, *end = strchr(json, '\n');
        size_t len = end ? (size_t)(end - json) : strlen(json);
        if (len >= cap)
            len = cap - 1;
        memcpy(line, json, len);
        line[len] = 0;
        return 1;
    }
    return 0;
}

/* The first number after a ':' in JSON, in tenths: 1 and *tenths set, or 0. */
static int first_number(const char *json, long *tenths)
{
    for (const char *p = strchr(json, ':'); p; p = strchr(p + 1, ':')) {
        const char *q = p + 1;
        int neg = *q == '-';
        q += neg;
        if (*q < '0' || *q > '9')
            continue;
        long v = 0;
        for (; *q >= '0' && *q <= '9'; q++)
            v = v * 10 + (*q - '0');
        v *= 10;
        if (*q == '.' && q[1] >= '0' && q[1] <= '9')
            v += q[1] - '0';
        *tenths = neg ? -v : v;
        return 1;
    }
    return 0;
}

int em_panel_tenths(const char *text, const char *name, const char *key)
{
    char line[256];
    long tenths;
    if (!find_line(text, name, line, sizeof line))
        return EM_NONE;
    if (key ? !em_json_number(line, key, &tenths) : !first_number(line, &tenths))
        return EM_NONE;
    return (int)tenths;
}

/* Whole units of KEY in property NAME's JSON, or EM_NONE. */
static int value(const char *text, const char *name, const char *key)
{
    int tenths = em_panel_tenths(text, name, key);
    return tenths == EM_NONE ? EM_NONE : tenths / 10;
}

void em_panel_parse(const char *text, struct em_panel *p)
{
    p->rpm = value(text, "engine.RPMSpeed", "RPMSpeed");
    p->kph = value(text, "driving.speedActual", "speedActual");
    p->gear = value(text, "driving.gear", "gear");
    /* engine.temperature's keys are not known yet (the car's log will tell): "coolant" first, then "engine" */
    p->coolant = value(text, "engine.temperature", "coolant");
    if (p->coolant == EM_NONE)
        p->coolant = value(text, "engine.temperature", "engine");
    p->oil = value(text, "engine.temperature", "oil");
    p->fuel_l = value(text, "sensors.fuel", "tanklevel");
    p->range_km = value(text, "sensors.fuel", "range");
}

static void text_centered(NbteCanvas *c, int cx, int y, const char *s, int scale, NbteColor color)
{
    nbte_text(c, cx - nbte_text_width(s, scale) / 2, y, s, scale, color);
}

static int rpm_angle(int rpm)
{
    if (rpm < 0)
        rpm = 0;
    if (rpm > EM_MAX_RPM)
        rpm = EM_MAX_RPM;
    return A0 + (int)((long)SWEEP * rpm / EM_MAX_RPM);
}

/* The dial: track, red zone, ticks with thousands, the lit arc up to RPM and the needle. */
static void draw_dial(NbteCanvas *c, int rpm)
{
    nbte_arc(c, CX, CY, R_OUT, R_IN, A0, rpm_angle(RED_RPM), TRACK);
    nbte_arc(c, CX, CY, R_OUT, R_IN, rpm_angle(RED_RPM), A0 + SWEEP, RED_TRACK);
    for (int k = 0; k <= EM_MAX_RPM / 1000; k++) {
        int a = rpm_angle(k * 1000), s, co;
        char label[4] = {(char)('0' + k), 0};
        nbte_needle(c, CX, CY, R_IN - 22, R_IN - 6, a, 4, k * 1000 >= RED_RPM ? RED : DIM);
        nbte_sincos(a, &s, &co);
        int lx = CX + ((R_IN - 48) * co >> 14), ly = CY + ((R_IN - 48) * s >> 14);
        text_centered(c, lx, ly - 10, label, 3, k * 1000 >= RED_RPM ? RED : DIM);
    }
    if (rpm == EM_NONE)
        return;
    NbteColor lit = rpm >= RED_RPM ? RED : ACCENT;
    if (rpm > 0)
        nbte_arc(c, CX, CY, R_OUT, R_IN, A0, rpm_angle(rpm), lit);
    nbte_needle(c, CX, CY, R_IN - 60, R_OUT + 4, rpm_angle(rpm), 6, lit);
}

/* One bottom block: a dim caption over a value. */
static void block(NbteCanvas *c, int cx, const char *caption, const char *v)
{
    text_centered(c, cx, 432, caption, 2, DIM);
    text_centered(c, cx, 462, v, 5, WHITE);
}

void em_panel_draw(NbteCanvas *c, const struct em_panel *p)
{
    char s[32];
    nbte_clear(c, NBTE_RGB(0, 0, 0));
    draw_dial(c, p->rpm);
    if (p->gear == EM_NONE)
        snprintf(s, sizeof s, "--");
    else
        em_gear_name(p->gear, s, sizeof s);
    text_centered(c, CX, CY - 70, s, 14, WHITE);
    if (p->rpm == EM_NONE)
        snprintf(s, sizeof s, "-- rpm");
    else
        snprintf(s, sizeof s, "%d rpm", p->rpm);
    text_centered(c, CX, CY + 48, s, 4, DIM);
    if (p->kph == EM_NONE)
        snprintf(s, sizeof s, "--");
    else
        snprintf(s, sizeof s, "%d", p->kph);
    block(c, 90, "km/h", s);
    if (p->coolant == EM_NONE)
        snprintf(s, sizeof s, "--");
    else
        snprintf(s, sizeof s, "%d\xc2\xb0", p->coolant);
    block(c, 270, "coolant", s);
    if (p->fuel_l == EM_NONE)
        snprintf(s, sizeof s, "--");
    else
        snprintf(s, sizeof s, "%d l", p->fuel_l);
    block(c, 450, "fuel", s);
    nbte_fill_rect(c, 0, 0, 2, EM_PANEL_SIZE, TRACK);       /* the seam to the list on the left */
}
