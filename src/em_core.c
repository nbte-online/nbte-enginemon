/* em_core.c - Engine Monitor value formatting (see em_core.h). */
#include "em_core.h"


const struct em_item EM_ITEMS[] = {
    {"engine.RPMSpeed", "Engine speed"},
    {"engine.temperature", "Temperatures"},
    {"engine.torque", "Torque"},
    {"engine.consumption", "Consumption"},
    {"driving.speedActual", "Road speed"},
    {"driving.gear", "Gear"},
    {"sensors.battery", "Battery"},
    {"sensors.temperatureExterior", "Outside"},
    {"sensors.fuel", "Fuel"},
    {"engine.status", "Engine status"},
};
const int EM_ITEM_COUNT = (int)(sizeof EM_ITEMS / sizeof EM_ITEMS[0]);

/* Parses a JSON number at P into tenths; 1 and *out, *end set on success. Digits past the first decimal are
 * skipped, an exponent is not supported (the CDS sends plain numbers). */
static int number_at(const char *p, long *out, const char **end)
{
    long v = 0;
    int neg = 0, digits = 0;
    while (*p == ' ')
        p++;
    if (*p == '-')
        neg = 1, p++;
    for (; *p >= '0' && *p <= '9'; p++, digits++)
        v = v * 10 + (*p - '0');
    v *= 10;
    if (*p == '.') {
        p++;
        if (*p >= '0' && *p <= '9')
            v += *p++ - '0', digits++;
        while (*p >= '0' && *p <= '9')
            p++;
    }
    if (!digits)
        return 0;
    *out = neg ? -v : v;
    if (end)
        *end = p;
    return 1;
}

/* "92", "-3.5": tenths as text, the decimal only when it is not zero. */
static void tenths_text(long t, char *out, size_t cap)
{
    long a = t < 0 ? -t : t;
    if (a % 10)
        snprintf(out, cap, "%s%ld.%ld", t < 0 ? "-" : "", a / 10, a % 10);
    else
        snprintf(out, cap, "%s%ld", t < 0 ? "-" : "", a / 10);
}

int em_json_number(const char *json, const char *key, long *tenths)
{
    size_t klen = strlen(key);
    const char *p = json;
    while (p && (p = strchr(p, '"')) != 0) {
        if (!strncmp(p + 1, key, klen) && p[1 + klen] == '"') {
            const char *q = p + 2 + klen;
            while (*q == ' ')
                q++;
            if (*q == ':' && number_at(q + 1, tenths, 0))
                return 1;
        }
        p++;
    }
    return 0;
}

int em_json_numbers(const char *json, char *out, size_t cap)
{
    size_t n = 0;
    int pairs = 0;
    const char *p = json;
    if (cap)
        out[0] = 0;
    while (p && (p = strchr(p, '"')) != 0) {
        const char *k = p + 1, *ke = strchr(k, '"');
        long v;
        const char *after;
        if (!ke)
            break;
        after = ke + 1;
        while (*after == ' ')
            after++;
        if (*after == ':' && number_at(after + 1, &v, &after)) {
            char cell[64], num[24];
            tenths_text(v, num, sizeof num);
            int len = snprintf(cell, sizeof cell, "%s%.*s %s", pairs ? ", " : "", (int)(ke - k), k, num);
            if (len > 0 && n + (size_t)len < cap) {
                memcpy(out + n, cell, (size_t)len + 1);
                n += (size_t)len;
            }
            pairs++;
            p = after;
            continue;
        }
        p = ke + 1;
    }
    return pairs;
}

/* driving.gear: 1 N, 2 R, 3 P, 4 D, 5..12 = D1..D8 (apps/hudtach README). */
void em_gear_name(int g, char *out, size_t cap)
{
    static const char *const fixed[] = {"--", "N", "R", "P", "D"};
    if (g >= 0 && g <= 4)
        snprintf(out, cap, "%s", fixed[g]);
    else if (g >= 5 && g <= 12)
        snprintf(out, cap, "D%d", g - 4);
    else
        snprintf(out, cap, "%d", g);
}

int em_format(int index, const char *json, char *out, size_t cap)
{
    long v;
    snprintf(out, cap, "--");
    if (!json || !*json || index < 0 || index >= EM_ITEM_COUNT)
        return 0;
    const char *cds = EM_ITEMS[index].cds;
    if (!strcmp(cds, "engine.RPMSpeed") && em_json_number(json, "RPMSpeed", &v)) {
        snprintf(out, cap, "%ld rpm", v / 10);
        return 1;
    }
    if (!strcmp(cds, "driving.speedActual") && em_json_number(json, "speedActual", &v)) {
        snprintf(out, cap, "%ld km/h", v / 10);
        return 1;
    }
    if (!strcmp(cds, "driving.gear") && em_json_number(json, "gear", &v)) {
        em_gear_name((int)(v / 10), out, cap);
        return 1;
    }
    if (!strcmp(cds, "sensors.fuel") && em_json_number(json, "tanklevel", &v)) {
        long range;
        if (em_json_number(json, "range", &range))
            snprintf(out, cap, "%ld l, range %ld km", v / 10, range / 10);
        else
            snprintf(out, cap, "%ld l", v / 10);
        return 1;
    }
    if (em_json_numbers(json, out, cap) > 0)
        return 1;
    snprintf(out, cap, "--");
    return 0;
}
