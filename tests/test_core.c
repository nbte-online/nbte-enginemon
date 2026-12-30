/* Host tests for em_core: JSON numbers and the value column of each row. */
#include "em_core.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static int item(const char *cds)
{
    for (int i = 0; i < EM_ITEM_COUNT; i++)
        if (!strcmp(EM_ITEMS[i].cds, cds))
            return i;
    assert(0);
    return -1;
}

static void test_number(void)
{
    long v = 0;
    assert(em_json_number("{\"RPMSpeed\":850}", "RPMSpeed", &v) && v == 8500);
    assert(em_json_number("{\"temperature\":{\"engine\": 92,\"oil\":-3.5}}", "oil", &v) && v == -35);
    assert(!em_json_number("{\"RPMSpeed\":\"x\"}", "RPMSpeed", &v));
    assert(!em_json_number("{\"RPM\":1}", "RPMSpeed", &v));
    assert(!em_json_number("{\"RPMSpeedX\":1}", "RPMSpeed", &v));
    assert(!em_json_number("", "RPMSpeed", &v));
    assert(em_json_number("{\"v\":12.345}", "v", &v) && v == 123);
    assert(!em_json_number("{\"v\":-}", "v", &v));
}

static void test_numbers(void)
{
    char out[64];
    assert(em_json_numbers("{\"temperature\":{\"engine\":92,\"oil\":104}}", out, sizeof out) == 2);
    assert(!strcmp(out, "engine 92, oil 104"));
    assert(em_json_numbers("{\"t\":-3.5,\"u\":4.0}", out, sizeof out) == 2 && !strcmp(out, "t -3.5, u 4"));
    assert(em_json_numbers("{\"status\":\"on\"}", out, sizeof out) == 0 && !out[0]);
    char tiny[12];
    assert(em_json_numbers("{\"a\":1,\"bbbbbbbbbb\":2}", tiny, sizeof tiny) == 2 && !strcmp(tiny, "a 1"));
}

static void test_format(void)
{
    char fuel[48];
    assert(em_format(item("sensors.fuel"),
                     "{\"fuel\":{\"range\":542,\"reserve\":0,\"tanklevel\":46}}", fuel, sizeof fuel));
    assert(!strcmp(fuel, "46 l, range 542 km"));
    char out[48];
    assert(em_format(item("engine.RPMSpeed"), "{\"RPMSpeed\":2450}", out, sizeof out) && !strcmp(out, "2450 rpm"));
    assert(em_format(item("driving.speedActual"), "{\"speedActual\":87}", out, sizeof out) &&
           !strcmp(out, "87 km/h"));
    assert(em_format(item("driving.gear"), "{\"gear\":7}", out, sizeof out) && !strcmp(out, "D3"));
    assert(em_format(item("driving.gear"), "{\"gear\":3}", out, sizeof out) && !strcmp(out, "P"));
    assert(em_format(item("engine.temperature"), "{\"temperature\":{\"engine\":90}}", out, sizeof out) &&
           !strcmp(out, "engine 90"));
    assert(!em_format(item("engine.status"), "{\"status\":\"x\"}", out, sizeof out) && !strcmp(out, "--"));
    assert(!em_format(0, 0, out, sizeof out) && !strcmp(out, "--"));
    assert(!em_format(EM_ITEM_COUNT, "{\"a\":1}", out, sizeof out));
}

int main(void)
{
    test_number();
    test_numbers();
    test_format();
    puts("em_core ok");
    return 0;
}
