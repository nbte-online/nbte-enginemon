/* em_core.h - Engine Monitor: the Car Data Service values it shows and how one value becomes a screen line.
 *
 * The HMI's Car Data Service hands a plugin each property as a small JSON text without the property's name, e.g.
 * engine.RPMSpeed -> {"RPMSpeed":850}. em_format() turns that text into the value column of one list row; it knows the
 * keys of the properties whose layout is known and otherwise lists every number it finds ("engine 90, oil 102").
 * Pure C, no HMI types: the host test (tests/test_core.c) runs it on the Mac.
 */
#ifndef EM_CORE_H
#define EM_CORE_H

#include "qnxmini.h"     /* size_t, snprintf, strchr on both builds */

#ifdef __cplusplus
extern "C" {
#endif

struct em_item {
    const char *cds;        /* Car Data Service property, e.g. "engine.temperature" */
    const char *label;      /* the left column */
};

extern const struct em_item EM_ITEMS[];
extern const int EM_ITEM_COUNT;

/* Number of the first "KEY": in JSON (any depth) in tenths (92.5 -> 925; more decimals are cut), 1 if found and
 * *tenths set, 0 otherwise. Integers only: the QNX build has no floating point formatting. */
int em_json_number(const char *json, const char *key, long *tenths);

/* Every "key": number pair of JSON as "key v, key v" (at most cap - 1 bytes). Returns the number of pairs. */
int em_json_numbers(const char *json, char *out, size_t cap);

/* driving.gear code as text: 1 N, 2 R, 3 P, 4 D, 5..12 D1..D8, 0 "--". */
void em_gear_name(int g, char *out, size_t cap);

/* The value column for item INDEX from its CDS JSON; "--" for no data. Returns 1 if a value was found. */
int em_format(int index, const char *json, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
