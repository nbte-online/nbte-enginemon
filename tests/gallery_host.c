/* gallery_host.c - draws one state of the full-screen view into a PNG for `nbte gallery` (see ../gallery.json).
 *
 *   gallery_host WIDTH HEIGHT PAGE ROW OUT.png < text     the values file, for page 2 the log rows, on stdin;
 *                                                         ROW is the focused log row, -1 for none
 */
#include "em_dash.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    static char values[16384];
    if (argc != 6) {
        fprintf(stderr, "usage: %s WIDTH HEIGHT PAGE ROW OUT.png < text\n", argv[0]);
        return 2;
    }
    int width = atoi(argv[1]), height = atoi(argv[2]);
    values[fread(values, 1, sizeof values - 1, stdin)] = 0;

    uint32_t *pixels = calloc((size_t)width * height, 4);
    NbteCanvas canvas;
    struct em_dash dash;
    nbte_canvas_init(&canvas, pixels, width, height, 4 * width);
    dash.page = atoi(argv[3]);
    em_dash_parse(dash.page == EM_PAGE_LOG ? "" : values, &dash);
    dash.page = atoi(argv[3]);
    dash.row = atoi(argv[4]);
    dash.recording = strstr(values, "Stop recording") != 0;
    dash.log = dash.page == EM_PAGE_LOG ? values : "";
    em_dash_draw(&canvas, 0, &dash);

    size_t room = nbte_png_max_size(width, height), work_size = nbte_png_work_size(width);
    unsigned char *png = malloc(room), *work = malloc(work_size);
    size_t length = nbte_png_encode(&canvas, png, room, work, work_size);
    FILE *out = fopen(argv[5], "wb");
    if (!length || !out || fwrite(png, 1, length, out) != length || fclose(out)) {
        perror(argv[5]);
        return 1;
    }
    return 0;
}
