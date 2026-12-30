/* em_log.h - what the engine log can record: the parameters, how each is read from the engine unit (DME) and how a
 * reply becomes a number. Integers only: the car's libc has no soft-float helpers for a plain C program.
 *
 * Every parameter is one UDS ReadDataByIdentifier (22 hi lo). Identifiers and scales differ between the families of
 * engine units (the same number may even mean another thing), so each parameter carries all four; did 0 = no known
 * identifier in that family, and then the log says so instead of asking for something else.
 * None of them has been checked on a car yet (NBT-241). */
#ifndef EM_LOG_H
#define EM_LOG_H

#include <stdint.h>

enum { EML_U8 = 1, EML_S8, EML_U16, EML_S16, EML_LEN };       /* EML_LEN: unsigned, 1 or 2 bytes as the reply has */
enum {
    EML_UNKNOWN = 0,
    EML_BX8,                             /* B38, B46, B48 in the F-series: the MEVD17 column */
    EML_MEVD17,                          /* N13, N20, N55, S55, N63TU, S63TU */
    EML_MG1,                             /* DME8FF: the later B-engines */
    EML_MSD,                             /* MSV90, MSD87: N52, N54, N74 */
    EML_DDE,                             /* diesels, F- and G-series */
    EML_OTHER                            /* a known unit whose table we do not have: no log */
};

typedef struct {
    uint16_t did;
    uint8_t type;
    int32_t num, den;                    /* value = raw * num / den + off */
    int16_t off;
    uint8_t dec;                         /* digits after the point */
} EmlSource;

typedef struct {
    const char *key;                     /* in log.conf; never changes */
    const char *label;                   /* the row on the screen and the CSV column */
    const char *unit;
    int kit;                             /* 1 = in "General engine logs" */
    EmlSource mevd17, mg1, msd, dde;
} EmlParam;

#define EML_MAX 48
#define EML_KIT_NAME "General engine logs"
extern const EmlParam EML_PARAMS[];
extern const int EML_COUNT;

/* Family by the unit's own index (the 3 bytes of 22 F150). */
int eml_family(const uint8_t index[3]);
const char *eml_family_name(int family);
/* How to read parameter i in this family (EML_UNKNOWN reads as MEVD17), NULL when nothing is known. */
const EmlSource *eml_source(int i, int family);
/* A reply to 22 `did` -> text. 1 = value, 0 = refused (7F 22 xx), -1 = not a reply this parameter can have. */
int eml_decode(const EmlSource *s, const uint8_t *resp, int n, char *out, int cap);

/* "key,key,..." <-> chosen[EML_COUNT]. Unknown keys are ignored. */
int eml_parse(const char *text, uint8_t *chosen);
int eml_print(const uint8_t *chosen, char *out, int cap);
int eml_is_kit(const uint8_t *chosen);   /* exactly the kit is chosen */
void eml_choose_kit(uint8_t *chosen);
/* seconds -> "h:mm:ss" */
void eml_clock(unsigned long s, char *out, int cap);

#endif
