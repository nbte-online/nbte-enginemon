/* test_dash.c - host test of em_dash: parsing the values and page files, drawing every page at both HMI sizes.
 *
 *   test_dash [OUT_DIR]     with OUT_DIR also saves dash-*.png (1440x476, the README's)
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

/* What the plugin writes to log.rows: the status line, four actions, the values. */
static const char *const ROWS =
    "DME_BX8, fault codes: 1\n"
    "Stop recording\t0:01:12, 72 rows\nSet marker\t1\nSend to nbte.online\tno logs yet\n"
    "General engine logs\tselected\n"
    "[x] Engine speed\t3150 rpm\n[x] Accelerator pedal\t18.4 %\n[x] Current gear\t7\n[x] Battery voltage\t14.21 V\n"
    "[x] Eccentric angle, target\t61.0 deg\n[x] Eccentric angle\t60.8 deg\n"
    "[x] Valvetronic motor rotor angle\t212 deg\n[x] Intake valve lift, target\t3.120 mm\n"
    "[x] Intake valve lift\t3.104 mm\n[x] Valvetronic motor current, nominal\t1.20 A\n"
    "[x] Valvetronic motor current\t1.18 A\n[  ] Valvetronic mode\t\n[  ] Pressure before the throttle\t\n";

static void test_parse(void)
{
    struct em_dash d;
    em_dash_parse(VALUES, &d);
    assert(d.v.rpm == 3150 && d.v.kph == 87 && d.v.gear == 11 && d.v.coolant == 91 && d.v.oil == 104);
    assert(d.outside == -3 && d.battery_dv == 142 && d.torque == 212 && d.consumption_dl == 74);
    em_dash_parse("", &d);
    assert(d.outside == EM_NONE && d.battery_dv == EM_NONE && d.v.rpm == EM_NONE);
    assert(!strcmp(d.status, "--"));
    em_dash_parse("engine.status\t{\"status\":2}\nengine.torque\t{\"torque\":5}\n", &d);
    assert(!strcmp(d.status, "status 2") && d.torque == 5);
    em_dash_where("page 1 rec 1\n", &d);
    assert(d.page == EM_PAGE_ENGINE && d.row == -1 && d.recording == 1);
    em_dash_where("page 2 row 39 rec 0\n", &d);
    assert(d.page == EM_PAGE_LOG && d.row == 39 && !d.recording);
    em_dash_where("", &d);
    assert(d.page == 0 && d.row == -1 && !d.recording);
    em_dash_where("page 9", &d);
    assert(d.page == 0);
}

/* Draws what the page file text WHERE says at W x H, checks it is not blank, optionally saves it as DIR/NAME. */
static void test_draw(const char *text, const char *where, int w, int h, const char *dir, const char *name)
{
    uint32_t *px = malloc((size_t)w * h * 4);
    NbteCanvas c;
    struct em_dash d;
    nbte_canvas_init(&c, px, w, h, 4 * w);
    em_dash_parse(text, &d);
    em_dash_where(where, &d);
    d.log = ROWS;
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
    test_draw("", "page 0", 1440, 476, 0, 0);
    test_draw("", "page 1", 1280, 423, 0, 0);
    test_draw(VALUES, "page 0", 1280, 423, 0, 0);
    test_draw(VALUES, "page 2 row 16 rec 1", 1280, 423, 0, 0);
    test_draw(VALUES, "page 0 rec 1", 1440, 476, dir, "dash-drive.png");
    test_draw(VALUES, "page 1", 1440, 476, dir, "dash-engine.png");
    test_draw(VALUES, "page 2 row 9 rec 1", 1440, 476, dir, "dash-log.png");
    test_draw(VALUES, "page 3", 1440, 476, dir, "dash-list.png");
    printf("em_dash ok\n");
    return 0;
}
