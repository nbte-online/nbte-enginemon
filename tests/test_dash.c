/* test_dash.c - host test of em_dash: parsing the values and page files, drawing both pages at both HMI sizes.
 *
 *   test_dash [OUT_DIR]     with OUT_DIR also saves dash-drive.png and dash-engine.png (1440x476, the README's)
 */
#include "em_dash.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const VALUES =
    "engine.RPMSpeed\t{\"RPMSpeed\":3150}\n"
    "driving.speedActual\t{\"speedActual\":87}\n"
    "driving.gear\t{\"gear\":11}\n"
    "engine.temperature\t{\"temperature\":{\"engine\":91,\"oil\":104}}\n"
    "sensors.fuel\t{\"fuel\":{\"range\":542,\"reserve\":0,\"tanklevel\":46}}\n"
    "sensors.temperatureExterior\t{\"temperatureExterior\":-3.5}\n"
    "sensors.battery\t{\"battery\":14.2}\n"
    "engine.torque\t{\"torque\":212}\n"
    "engine.consumption\t{\"consumption\":7.4}\n";

static void test_parse(void)
{
    struct em_dash d;
    em_dash_parse(VALUES, &d);
    assert(d.v.rpm == 3150 && d.v.kph == 87 && d.v.gear == 11 && d.v.coolant == 91 && d.v.oil == 104);
    assert(d.outside == -3 && d.battery_dv == 142 && d.torque == 212 && d.consumption_dl == 74);
    em_dash_parse("", &d);
    assert(d.outside == EM_NONE && d.battery_dv == EM_NONE && d.v.rpm == EM_NONE);
    assert(em_dash_page("page 1\n") == 1 && em_dash_page("") == 0 && em_dash_page("page 9") == 0);
}

/* Draws page PAGE at W x H, checks it is not blank, optionally saves it as DIR/NAME. */
static void test_draw(const char *text, int page, int w, int h, const char *dir, const char *name)
{
    uint32_t *px = malloc((size_t)w * h * 4);
    NbteCanvas c;
    struct em_dash d;
    nbte_canvas_init(&c, px, w, h, 4 * w);
    em_dash_parse(text, &d);
    d.page = page;
    em_dash_draw(&c, 0, &d);
    int lit = 0;
    for (int i = 0; i < w * h; i++)
        lit += (px[i] & 0xffffff) != 0;
    assert(lit > 10000);
    if (dir) {
        char path[512];
        size_t cap = nbte_png_max_size(w, h), ws = nbte_png_work_size(w);
        unsigned char *png = malloc(cap), *work = malloc(ws);
        size_t n = nbte_png_encode(&c, png, cap, work, ws);
        snprintf(path, sizeof path, "%s/%s", dir, name);
        FILE *f = fopen(path, "wb");
        assert(n && f && fwrite(png, 1, n, f) == n);
        fclose(f);
        free(png);
        free(work);
    }
    free(px);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : 0;
    test_parse();
    test_draw("", 0, 1440, 476, 0, 0);
    test_draw("", 1, 1280, 423, 0, 0);
    test_draw(VALUES, 0, 1280, 423, 0, 0);
    test_draw(VALUES, 0, 1440, 476, dir, "dash-drive.png");
    test_draw(VALUES, 1, 1440, 476, dir, "dash-engine.png");
    printf("em_dash ok\n");
    return 0;
}
