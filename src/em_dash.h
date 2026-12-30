/* em_dash.h - Engine Monitor's full-screen view: the values it shows and how it draws them below the HMI's title.
 *
 * The plugin writes the last CDS text of every property to /dev/shmem/enginemon/values ("property<TAB>json" lines)
 * and the page the knob chose to /dev/shmem/enginemon/page. The view program (view_main.c) reads both, and
 * em_dash_draw() paints one page on a canvas of any size (1440x476 on the 10.25" HMI, 1280x423 on the 8.8"):
 *   page 0 "Drive":  the rpm dial with the gear, road speed, coolant / oil / fuel on the right;
 *   page 1 "Engine": six tiles - coolant, oil, outside, battery, torque, consumption.
 * Text uses the unit's own UI font when the program could read it, else the SDK's bitmap font. Pure C on an
 * NbteCanvas, integer maths: the host test draws both pages and saves the pictures.
 */
#ifndef EM_DASH_H
#define EM_DASH_H

#include "em_panel.h"
#include "nbte_ttf.h"

#define EM_DASH_PAGES 2

struct em_dash {
    struct em_panel v;          /* rpm, speed, gear, coolant, oil, fuel, range */
    int outside, battery_dv;    /* degrees C; volts in tenths */
    int torque, consumption_dl; /* Nm; l/100 km in tenths */
    int page;                   /* 0 .. EM_DASH_PAGES - 1 */
};

/* Fills D's values from the values file text; what is not found is EM_NONE. The page is left as it is. */
void em_dash_parse(const char *text, struct em_dash *d);

/* The page in the page file's text ("page N"), 0 when there is none; kept in range. */
int em_dash_page(const char *text);

/* Paints the whole canvas: page D->page. FONT may be 0 (the bitmap font). */
void em_dash_draw(NbteCanvas *c, NbteFont *font, const struct em_dash *d);

#endif
