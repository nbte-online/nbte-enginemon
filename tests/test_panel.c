/* test_panel.c - host test of em_panel: parsing the values file and drawing the panel.
 *
 *   test_panel [OUT.png]     with OUT.png also saves a sample frame (README's panel.png)
 */
#include "em_panel.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_parse(void)
{
    struct em_panel p;
    em_panel_parse("engine.RPMSpeed\t{\"RPMSpeed\":2450}\n"
                   "driving.gear\t{\"gear\":7}\n"
                   "sensors.fuel\t{\"fuel\":{\"range\":542,\"reserve\":0,\"tanklevel\":46}}\n"
                   "engine.temperature\t{\"temperature\":{\"engine\":91,\"oil\":104}}\n", &p);
    assert(p.rpm == 2450 && p.gear == 7 && p.fuel_l == 46 && p.range_km == 542);
    assert(p.coolant == 91 && p.oil == 104);
    assert(p.kph == EM_NONE);
    em_panel_parse("", &p);
    assert(p.rpm == EM_NONE && p.gear == EM_NONE && p.fuel_l == EM_NONE);
    /* a property name that only starts like another one is not taken */
    em_panel_parse("engine.RPMSpeedX\t{\"RPMSpeed\":1}\nengine.RPMSpeed\t{\"RPMSpeed\":900}", &p);
    assert(p.rpm == 900);
}

/* Draws P, checks the canvas is not blank, optionally saves it. */
static void test_draw(const struct em_panel *p, const char *out)
{
    static uint32_t px[EM_PANEL_SIZE * EM_PANEL_SIZE];
    NbteCanvas c;
    nbte_canvas_init(&c, px, EM_PANEL_SIZE, EM_PANEL_SIZE, 4 * EM_PANEL_SIZE);
    em_panel_draw(&c, p);
    int lit = 0;
    for (int i = 0; i < EM_PANEL_SIZE * EM_PANEL_SIZE; i++)
        lit += (px[i] & 0xffffff) != 0;
    assert(lit > 5000);
    if (!out)
        return;
    size_t cap = nbte_png_max_size(EM_PANEL_SIZE, EM_PANEL_SIZE), ws = nbte_png_work_size(EM_PANEL_SIZE);
    unsigned char *png = malloc(cap), *work = malloc(ws);
    size_t n = nbte_png_encode(&c, png, cap, work, ws);
    FILE *f = fopen(out, "wb");
    assert(n && f && fwrite(png, 1, n, f) == n);
    fclose(f);
    free(png);
    free(work);
}

int main(int argc, char **argv)
{
    test_parse();
    struct em_panel none = {EM_NONE, EM_NONE, EM_NONE, EM_NONE, EM_NONE, EM_NONE, EM_NONE};
    test_draw(&none, 0);
    struct em_panel red = {6800, 152, 8, 104, 118, 12, 140};
    test_draw(&red, 0);
    struct em_panel sample = {3150, 87, 7, 91, 104, 46, 542};
    test_draw(&sample, argc > 1 ? argv[1] : 0);
    printf("em_panel ok\n");
    return 0;
}
