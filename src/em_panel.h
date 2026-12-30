/* em_panel.h - Engine Monitor's right-hand panel: the values it shows and how it draws them on a 540x540 canvas.
 *
 * The plugin writes the last CDS text of every property to /dev/shmem/enginemon/values, one "property<TAB>json" line
 * each. The panel program (panel_main.c) reads that file, em_panel_parse() picks the numbers it draws, and
 * em_panel_draw() paints the rpm dial with the gear in the middle, road speed, coolant and fuel. Pure C on an
 * NbteCanvas: the host test draws it on the Mac and saves the picture.
 */
#ifndef EM_PANEL_H
#define EM_PANEL_H

#include "nbte_draw.h"

#define EM_NONE (-999999)       /* a value the car did not send */
#define EM_PANEL_SIZE 540
#define EM_MAX_RPM 7000

struct em_panel {
    int rpm, kph, gear;         /* gear: the CDS code, 3 P, 4 D, 5..12 D1..D8 */
    int coolant, oil;           /* degrees C */
    int fuel_l, range_km;
};

/* Fills P from the values file text; every value it does not find is EM_NONE. */
void em_panel_parse(const char *text, struct em_panel *p);

/* Property NAME's KEY (KEY 0: its first number) in tenths from the values file text, or EM_NONE. */
int em_panel_tenths(const char *text, const char *name, const char *key);

/* Paints the whole canvas, laid out for 540x540. */
void em_panel_draw(NbteCanvas *c, const struct em_panel *p);

#endif
