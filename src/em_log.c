/* em_log.c - see em_log.h */
#include "qnxmini.h"
#include "em_log.h"

#define SAME(...) .mevd17 = {__VA_ARGS__}, .mg1 = {__VA_ARGS__}

const EmlParam EML_PARAMS[] = {
    /* what ties the log to the moment */
    {"rpm", "Engine speed", "rpm", 1, {0x4807, EML_U16, 1, 4, 0, 0}, .mg1 = {0x4807, EML_S16, 1, 2, 0, 0},
     .msd = {0x4807, EML_U16, 1, 1, 0, 0}, .dde = {0x427F, EML_U16, 6000, 65535, 0, 0}},
    {"pedal", "Accelerator pedal", "%", 1, {0x480B, EML_U16, 100, 65535, 0, 1},
     .mg1 = {0x480B, EML_S16, 100, 8192, 0, 1},
     .msd = {0x480B, EML_U8, 100, 256, 0, 1}, .dde = {0x4232, EML_U16, 100, 65535, 0, 1}},
    {"gear", "Current gear", "", 1, SAME(0x5881, EML_U8, 1, 1, 0, 0),
     .msd = {0x5881, EML_U8, 1, 1, 0, 0}, .dde = {0x4F7A, EML_U8, 1, 1, 0, 0}},
    {"battery", "Battery voltage", "V", 1, SAME(0x5853, EML_U16, 1, 1000, 0, 2),
     .msd = {0x460B, EML_U16, 1, 4000, 6, 2}, .dde = {0x428D, EML_U16, 1, 4000, 6, 2}},
    /* Valvetronic: asked for and reached */
    {"ecc_target", "Eccentric angle, target", "deg", 1, SAME(0x589E, EML_U16, 1, 10, 0, 1)},
    {"ecc", "Eccentric angle", "deg", 1, SAME(0x58A2, EML_U16, 1, 10, 0, 1)},
    {"vvt_rotor", "Valvetronic motor rotor angle", "deg", 1, SAME(0x5877, EML_U16, 1, 1, 0, 0)},
    {"lift_target", "Intake valve lift, target", "mm", 1, SAME(0x4603, EML_U16, 1, 1000, 0, 3)},
    {"lift", "Intake valve lift", "mm", 1, SAME(0x4602, EML_U16, 1, 1000, 0, 3)},
    /* Valvetronic: the effort */
    {"vvt_cur_target", "Valvetronic motor current, nominal", "A", 1, SAME(0x587B, EML_S16, 25, 4096, 0, 2)},
    {"vvt_cur", "Valvetronic motor current", "A", 1, SAME(0x58BB, EML_S16, 25, 4096, 0, 2)},
    {"vvt_duty", "Valvetronic motor duty", "%", 1, SAME(0x58CC, EML_S16, 25, 8192, 0, 1)},
    /* Valvetronic: the unit's own monitors, 0 or 1 */
    {"mon_steady", "Monitor: steady-state deviation", "", 1, SAME(0x4510, EML_U8, 1, 1, 0, 0)},
    {"mon_osc", "Monitor: oscillating controller", "", 1, SAME(0x4511, EML_U8, 1, 1, 0, 0)},
    {"mon_warn", "Monitor: overload current warning", "", 1, SAME(0x4512, EML_U8, 1, 1, 0, 0)},
    {"mon_over", "Monitor: overload", "", 1, SAME(0x4513, EML_U8, 1, 1, 0, 0)},
    /* VANOS */
    {"in_spread_target", "Intake spread, target", "degCA", 1, SAME(0x452B, EML_S16, 1, 10, 0, 1)},
    {"in_spread", "Intake spread", "degCA", 1, SAME(0x452E, EML_S16, 1, 10, 0, 1)},
    {"ex_spread_target", "Exhaust spread, target", "degCA", 1, SAME(0x452A, EML_S16, 1, 10, 0, 1)},
    {"ex_spread", "Exhaust spread", "degCA", 1, SAME(0x452C, EML_S16, 1, 10, 0, 1)},
    {"in_open_target", "Intake valve opens, target", "degCA", 1, {0x581B, EML_S16, 1, 128, 0, 1},
     .mg1 = {0x581B, EML_S16, 1, 64, 0, 1}},
    {"in_open", "Intake valve opens", "degCA", 1, {0x581A, EML_S16, 1, 128, 0, 1},
     .mg1 = {0x581A, EML_S16, 1, 64, 0, 1}},
    {"ex_close_target", "Exhaust valve closes, target", "degCA", 1, {0x581D, EML_S16, 1, 128, 0, 1},
     .mg1 = {0x581D, EML_S16, 1, 64, 0, 1}},
    {"ex_close", "Exhaust valve closes", "degCA", 1, {0x581C, EML_S16, 1, 128, 0, 1},
     .mg1 = {0x581C, EML_S16, 1, 64, 0, 1}},
    {"in_duty", "Intake VANOS duty", "%", 1, {0x4A7A, EML_U16, 25, 16384, 0, 1},
     .mg1 = {0x4A7A, EML_S16, 25, 8192, 0, 1},
     .msd = {0x4A7A, EML_U16, 25, 16384, 0, 1}},
    {"ex_duty", "Exhaust VANOS duty", "%", 1, {0x4A7B, EML_U16, 25, 16384, 0, 1},
     .mg1 = {0x4A7B, EML_S16, 25, 8192, 0, 1},
     .msd = {0x4A7B, EML_U16, 25, 16384, 0, 1}},
    /* the conditions */
    {"coolant", "Coolant temperature", "C", 1, {0x4300, EML_U8, 3, 4, -48, 0}, .mg1 = {0x4300, EML_S16, 1, 10, -273, 0},
     .msd = {0x4300, EML_U8, 3, 4, -48, 0}, .dde = {0x461B, EML_U16, 1, 100, -100, 0}},
    {"oil_temp", "Oil temperature", "C", 1, SAME(0x4402, EML_LEN, 3, 4, -48, 0),
     .msd = {0x4402, EML_S16, 1, 10, 0, 0}, .dde = {0x4517, EML_U16, 1, 100, -100, 0}},
    {"oil_press", "Oil pressure", "hPa", 1, SAME(0x586F, EML_S16, 1, 1, 0, 0),
     .dde = {0x4B5E, EML_U16, 1, 1, 0, 0}},
    /* more to choose from */
    {"vvt_faults", "Valvetronic position faults, count", "", 0, SAME(0x589D, EML_U16, 1, 1, 0, 0)},
    {"idle_target", "Idle speed, target", "rpm", 0, {0x4808, EML_U16, 1, 4, 0, 0}, .mg1 = {0x4808, EML_S16, 1, 2, 0, 0},
     .msd = {0x4808, EML_U16, 1, 1, 0, 0}},
    {"ecc_rel", "Eccentric angle, relative", "deg", 0, SAME(0x58A6, EML_S16, 1, 10, 0, 1)},
    {"lift_adapt", "Valve lift adaptation offset", "mm", 0, SAME(0x4501, EML_S16, 1, 1000, 0, 3)},
    {"vvt_mode", "Valvetronic mode", "", 0, SAME(0x58C9, EML_U8, 1, 1, 0, 0)},
    {"vvt_relay", "Valvetronic relay voltage", "V", 0, SAME(0x58CD, EML_U8, 1, 10, 0, 1)},
    {"boost", "Pressure before the throttle", "hPa", 0, SAME(0x4205, EML_U16, 5, 64, 0, 0),
     .msd = {0x4205, EML_U16, 5434, 65535, 0, 0}},
};
const int EML_COUNT = (int)(sizeof EML_PARAMS / sizeof EML_PARAMS[0]);

/* index -> unit: facts from public index lists. A known unit whose table we have not seen is EML_OTHER: its numbers
 * would look right and be wrong. B38/B46/B48 (1D20-1D26) read with the MEVD17 scales, not with those of MG1. */
static const struct { uint16_t index; uint8_t family; } UNITS[] = {
    {0x1D20, EML_BX8}, {0x1D22, EML_BX8}, {0x1D24, EML_BX8}, {0x1D26, EML_BX8},
    {0x13F0, EML_MEVD17}, {0x17F0, EML_MEVD17}, {0x1810, EML_MEVD17}, {0x1910, EML_MEVD17}, {0x2220, EML_MEVD17},
    {0x1A10, EML_MEVD17}, {0x1A20, EML_MEVD17}, {0x1EA0, EML_MEVD17},                   /* S63TU, N63TU, S55 */
    {0x2422, EML_MG1}, {0x2424, EML_MG1}, {0x2426, EML_MG1}, {0x2427, EML_MG1}, {0x2428, EML_MG1}, {0x2429, EML_MG1},
    {0x242A, EML_MG1}, {0x242C, EML_MG1}, {0x242E, EML_MG1}, {0x2460, EML_MG1}, {0x25A0, EML_MG1}, {0x25A2, EML_MG1},
    {0x26B4, EML_MG1}, {0x26B8, EML_MG1}, {0x26BC, EML_MG1}, {0x26E0, EML_MG1}, {0x26E4, EML_MG1}, {0x26E8, EML_MG1},
    {0x2930, EML_MG1},
    {0x1370, EML_MSD}, {0x1380, EML_MSD}, {0x13E0, EML_MSD},                            /* N54, N74, N52 */
    {0x1740, EML_DDE}, {0x18A0, EML_DDE}, {0x1920, EML_DDE}, {0x17B0, EML_DDE}, {0x17B4, EML_DDE}, {0x17B8, EML_DDE},
    {0x17BC, EML_DDE}, {0x1EF0, EML_DDE}, {0x1F70, EML_DDE}, {0x1F80, EML_DDE}, {0x1F90, EML_DDE}, {0x1FA0, EML_DDE},
    {0x1FE8, EML_DDE}, {0x1FF0, EML_DDE}, {0x1FF4, EML_DDE}, {0x1FF8, EML_DDE}, {0x2670, EML_DDE}, {0x2674, EML_DDE},
    {0x2678, EML_DDE}, {0x267C, EML_DDE},
    {0x1090, EML_OTHER}, {0x10A0, EML_OTHER}, {0x1780, EML_OTHER}, {0x19E0, EML_OTHER}, {0x28E0, EML_OTHER},
    {0x2C80, EML_OTHER}, {0x2E00, EML_OTHER},
};

int eml_family(const uint8_t x[3]) {
    const unsigned v = (unsigned)x[1] << 8 | x[2];
    if (x[0] != 0x0F) return EML_UNKNOWN;
    for (unsigned i = 0; i < sizeof UNITS / sizeof UNITS[0]; i++) if (UNITS[i].index == v) return UNITS[i].family;
    return EML_UNKNOWN;
}

const char *eml_family_name(int family) {
    static const char *const name[] = {"unknown", "DME_BX8", "MEVD17", "MG1", "MSV90/MSD87", "DDE diesel", "other"};
    return family > 0 && family <= EML_OTHER ? name[family] : name[0];
}

const EmlSource *eml_source(int i, int family) {
    if (i < 0 || i >= EML_COUNT || family == EML_OTHER) return 0;
    const EmlParam *p = &EML_PARAMS[i];
    const EmlSource *s = family == EML_MG1 ? &p->mg1 : family == EML_MSD ? &p->msd
                       : family == EML_DDE ? &p->dde : &p->mevd17;
    return s->did ? s : 0;
}

/* raw * num / den + off with s->dec digits, rounded half away from zero */
static void format_value(const EmlSource *s, int32_t raw, char *out, int cap) {
    int32_t top = raw * s->num + (int32_t)s->off * s->den;   /* at most 65535 * 6000 */
    const int neg = top < 0;
    uint32_t v = (uint32_t)(neg ? -top : top), den = (uint32_t)s->den, scale = 1;
    uint32_t whole = v / den, rest = v % den, frac = 0;
    for (int d = 0; d < s->dec; d++) {
        rest *= 10;
        frac = frac * 10 + rest / den;
        rest %= den;
        scale *= 10;
    }
    if (rest * 2 >= den && ++frac >= scale) { frac -= scale; whole++; }
    const char *sign = neg && (whole || frac) ? "-" : "";
    if (s->dec) snprintf(out, (size_t)cap, "%s%u.%0*u", sign, (unsigned)whole, s->dec, (unsigned)frac);
    else snprintf(out, (size_t)cap, "%s%u", sign, (unsigned)whole);
}

int eml_decode(const EmlSource *s, const uint8_t *r, int n, char *out, int cap) {
    if (cap > 0) out[0] = 0;
    if (n >= 3 && r[0] == 0x7F && r[1] == 0x22) return 0;
    if (n < 4 || r[0] != 0x62 || (r[1] << 8 | r[2]) != s->did) return -1;
    const int len = n - 3;
    const int want = s->type == EML_LEN ? (len == 1 ? 1 : 2) : s->type == EML_U8 || s->type == EML_S8 ? 1 : 2;
    if (len != want) return -1;                              /* another layout than we know: no guessing */
    int32_t raw = want == 1 ? r[3] : r[3] << 8 | r[4];
    if (s->type == EML_S8 && raw > 127) raw -= 256;
    if (s->type == EML_S16 && raw > 32767) raw -= 65536;
    format_value(s, raw, out, cap);
    return 1;
}

int eml_parse(const char *text, uint8_t *chosen) {
    int n = 0;
    memset(chosen, 0, (size_t)EML_COUNT);
    while (*text) {
        size_t len = 0;
        while (text[len] && text[len] != ',' && text[len] != '\n' && text[len] != '\r') len++;
        for (int i = 0; i < EML_COUNT; i++)
            if (strlen(EML_PARAMS[i].key) == len && !strncmp(EML_PARAMS[i].key, text, len) && !chosen[i]) {
                chosen[i] = 1;
                n++;
            }
        text += len;
        if (*text) text++;
    }
    return n;
}

int eml_print(const uint8_t *chosen, char *out, int cap) {
    int len = 0;
    out[0] = 0;
    for (int i = 0; i < EML_COUNT; i++) {
        if (!chosen[i]) continue;
        int k = snprintf(out + len, (size_t)(cap - len), "%s%s", len ? "," : "", EML_PARAMS[i].key);
        if (k < 0 || k >= cap - len) { out[len] = 0; return -1; }
        len += k;
    }
    return len;
}

int eml_is_kit(const uint8_t *chosen) {
    for (int i = 0; i < EML_COUNT; i++) if (!!chosen[i] != !!EML_PARAMS[i].kit) return 0;
    return 1;
}

void eml_choose_kit(uint8_t *chosen) {
    for (int i = 0; i < EML_COUNT; i++) chosen[i] = (uint8_t)(EML_PARAMS[i].kit != 0);
}

void eml_clock(unsigned long s, char *out, int cap) {
    snprintf(out, (size_t)cap, "%lu:%02lu:%02lu", s / 3600, s / 60 % 60, s % 60);
}
