/* test_log.c - em_log.c and em_files.c on the host: argv[1] is a folder to work in */
#include "qnxmini.h"
#include "em_log.h"
#include "em_files.h"
#include <assert.h>

static int at(const char *key) {
    for (int i = 0; i < EML_COUNT; i++) if (!strcmp(EML_PARAMS[i].key, key)) return i;
    assert(0);
    return -1;
}
static void is(const char *key, int family, unsigned raw, int bytes, const char *want) {
    char out[16];
    const EmlSource *s = eml_source(at(key), family);
    uint8_t r[5] = {0x62, (uint8_t)(s->did >> 8), (uint8_t)s->did,
                    (uint8_t)(bytes == 1 ? raw : raw >> 8), (uint8_t)raw};
    assert(eml_decode(s, r, 3 + bytes, out, sizeof out) == 1);
    if (strcmp(out, want)) { printf("%s: %s, expected %s\n", key, out, want); assert(0); }
}
static int family(unsigned index) {
    const uint8_t x[3] = {0x0F, (uint8_t)(index >> 8), (uint8_t)index};
    return eml_family(x);
}
static void touch(const char *dir, const char *name) {
    char p[300];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    int fd = open(p, O_WRONLY | O_CREAT, 0644);
    assert(fd >= 0);
    close(fd);
}

static void test_params(void) {
    char out[1200];
    uint8_t c[EML_MAX], back[EML_MAX];
    assert(EML_COUNT <= EML_MAX && !strcmp(EML_PARAMS[0].key, "rpm"));
    is("rpm", EML_MEVD17, 2801, 2, "700");
    is("rpm", EML_MG1, 1401, 2, "701");                      /* 700.5 rounds up */
    is("pedal", EML_MEVD17, 65535, 2, "100.0");
    is("battery", EML_MEVD17, 14205, 2, "14.21");
    is("vvt_duty", EML_MEVD17, 0xFFFF, 2, "0.0");            /* -0.003: no "-0.0" */
    is("vvt_cur", EML_MEVD17, 0xFF38, 2, "-1.22");
    is("coolant", EML_MEVD17, 0, 1, "-48");
    is("coolant", EML_MG1, 3650, 2, "92");
    is("rpm", EML_BX8, 2801, 2, "700");                      /* B46/B48: the MEVD17 scale, not that of MG1 */
    is("in_duty", EML_BX8, 32768, 2, "50.0");
    is("in_duty", EML_MG1, 16384, 2, "50.0");
    is("in_open", EML_MG1, 0xFD60, 2, "-10.5");
    is("rpm", EML_MSD, 700, 2, "700");
    is("battery", EML_MSD, 32840, 2, "14.21");
    is("boost", EML_MSD, 65535, 2, "5434");
    is("rpm", EML_DDE, 65535, 2, "6000");                    /* the largest product still fits */
    is("oil_temp", EML_DDE, 19800, 2, "98");
    is("oil_temp", EML_MG1, 195, 1, "98");
    is("oil_temp", EML_MG1, 195, 2, "98");
    is("lift", EML_MG1, 9999, 2, "9.999");
    is("ecc", EML_UNKNOWN, 385, 2, "38.5");
    assert(!eml_source(at("ecc"), EML_DDE) && !eml_source(at("ecc"), EML_MSD) && !eml_source(at("rpm"), EML_OTHER));
    const EmlSource *s = eml_source(at("ecc"), EML_MEVD17);
    assert(eml_decode(s, (const uint8_t *)"\x7f\x22\x31", 3, out, 16) == 0 && !out[0]);
    assert(eml_decode(s, (const uint8_t *)"\x62\x58\xa3\0\1", 5, out, 16) == -1);      /* another identifier */
    assert(eml_decode(s, (const uint8_t *)"\x62\x58\xa2\1", 4, out, 16) == -1);        /* another length */
    for (int i = 0; i < EML_COUNT; i++)
        for (int j = 0; j < i; j++) assert(strcmp(EML_PARAMS[i].key, EML_PARAMS[j].key));
    assert(family(0x17F0) == EML_MEVD17);
    assert(family(0x1D22) == EML_BX8);
    assert(family(0x2424) == EML_MG1);
    assert(family(0x13E0) == EML_MSD);
    assert(!strcmp(eml_family_name(EML_OTHER), "other") && !strcmp(eml_family_name(EML_BX8), "DME_BX8"));
    for (int i = 0; i < EML_COUNT; i++)
        assert(!EML_PARAMS[i].kit || (eml_source(i, EML_BX8) && eml_source(i, EML_MG1)));
    assert(family(0x17B0) == EML_DDE);
    assert(family(0x28E0) == EML_OTHER);
    assert(family(0xFFFF) == EML_UNKNOWN);

    eml_choose_kit(c);
    assert(eml_is_kit(c) && eml_print(c, out, sizeof out) > 0 && eml_parse(out, back) == 29
           && !memcmp(c, back, (size_t)EML_COUNT));
    c[at("boost")] = 1;
    assert(!eml_is_kit(c));
    assert(eml_parse("rpm,nosuch,ecc\n", c) == 2 && c[0] && c[at("ecc")] && !c[at("ecc_target")]);
    eml_clock(3725, out, 16);
    assert(!strcmp(out, "1:02:05"));
}

static void test_files(const char *dir) {
    char out[300];
    EmfCount n;
    mkdir(dir, 0755);
    touch(dir, "engine-20261230-101500.csv");
    touch(dir, "engine-20261230-111500.csv");
    touch(dir, "engine-20261230-1115.csv");              /* not ours: left alone */
    touch(dir, "notes.csv");
    emf_count(dir, "engine-20261230-111500.csv", &n);
    assert(n.fresh == 1 && !n.waiting && !n.sent);
    assert(emf_send(dir, "engine-20261230-111500.csv") == 1);
    emf_count(dir, "", &n);
    assert(n.fresh == 1 && n.waiting == 1);
    for (int i = 0; i < 25; i++) {
        snprintf(out, sizeof out, "engine-20270101-1015%02d.csv", i);
        touch(dir, out);
    }
    emf_trim(dir);
    emf_count(dir, "", &n);
    assert(n.fresh == EMF_KEEP_NEW - 1 && n.waiting == 1);
    snprintf(out, sizeof out, "%s/engine-20270101-101524.csv", dir);
    assert(access(out, F_OK) == 0);                          /* the newest stays */
    snprintf(out, sizeof out, "%s/notes.csv", dir);
    assert(access(out, F_OK) == 0);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    test_params();
    test_files(argv[1]);
    puts("em_log ok");
    return 0;
}
