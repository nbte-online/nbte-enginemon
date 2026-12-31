/* em_dash.h - Engine Monitor's full-screen view: the values it shows and how it draws them below the HMI's title.
 *
 * The plugin writes the last CDS text of every property to /dev/shmem/enginemon/values ("property<TAB>json" lines)
 * and where the knob is to /dev/shmem/enginemon/page ("page N row R rec B"). The view program (view_main.c) reads
 * both, and em_dash_draw() paints one page on a canvas of any size (1440x476 on the 10.25" HMI, 1280x423 on the 8.8"):
 *   page 0 "Drive":        the rpm dial with the gear, road speed, coolant / oil / fuel on the right;
 *   page 1 "Engine":       eight tiles, the rest of what the iDrive list shows;
 *   page 2 "Record a log": the rows of the log screen, which the plugin writes to /dev/shmem/enginemon/log.rows: the
 *                          actions on the left, the values with their ticks on the right. ROW is the focused row,
 *                          -1 while the knob is still on the pages;
 *   page 3 "iDrive list":  what a press does: back to the list in the stock look.
 * The names of the pages are the strip at the bottom; on page 2 with a focused row it is the log's own status line.
 * Text uses the unit's own UI font when the program could read it, else the SDK's bitmap font. Pure C on an
 * NbteCanvas, integer maths: the host test draws both pages and saves the pictures.
 */
#ifndef EM_DASH_H
#define EM_DASH_H

#include "em_panel.h"
#include "nbte_ttf.h"

enum { EM_PAGE_DRIVE, EM_PAGE_ENGINE, EM_PAGE_LOG, EM_PAGE_LIST, EM_DASH_PAGES };
#define EM_DASH_ACTIONS 4       /* the log's rows before its values: start, marker, send, the kit */

struct em_dash {
    struct em_panel v;          /* rpm, speed, gear, coolant, oil, fuel, range */
    int outside, battery_dv;    /* degrees C; volts in tenths */
    int torque, consumption_dl; /* Nm; l/100 km in tenths */
    char status[48];            /* engine.status as the list shows it */
    int page;                   /* 0 .. EM_DASH_PAGES - 1 */
    int row, recording;         /* the log's focused row or -1; 1 while a log is recorded */
    const char *log;            /* log.rows: the status line, then "name<TAB>value" lines; may be 0 */
};

/* Fills D's values from the values file text; what is not found is EM_NONE. The page is left as it is. */
void em_dash_parse(const char *text, struct em_dash *d);

/* The page file's text ("page N row R rec B") into D; what is missing is page 0, row -1, rec 0. */
void em_dash_where(const char *text, struct em_dash *d);

/* Paints the whole canvas: page D->page. FONT may be 0 (the bitmap font). */
void em_dash_draw(NbteCanvas *c, NbteFont *font, const struct em_dash *d);

#endif
