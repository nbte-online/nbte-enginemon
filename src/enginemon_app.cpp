// enginemon_app.cpp - libEngineMon.so: "Engine Monitor" screen in iDrive (My Vehicle > Apps) for NBT Evo.
//
// The head unit already knows the engine data: the HMI's Car Data Service (CDS) sends it to any plugin that asks.
// This plugin asks only while its screen is shown and stops asking when it is hidden, so a closed Engine Monitor
// costs the head unit nothing. While shown, the CDS calls only store the JSON text (no drawing on the HMI thread);
// a 500 ms timer rebuilds the list once, and only if a value changed. No daemon, no diagnostic requests, read only.
// Diagnostic reads happen only in the engine log, and only while the owner records one (em_logscreen.hpp).
//
// Two looks with the same functions (NBT-243), and the owner's choice between them is remembered:
//   the list (the default): the stock iDrive look. Its first row, "Open full screen", goes to the other look;
//   the full screen (NBT-218): an ordinary hmiState whose title bar stays the HMI's, and a program, enginemon-view,
//   that draws everything below it in its own window while the state has the focus (nbte_appview.hpp:
//   /dev/shmem/enginemon/view). A popup or a notification takes the focus and the window hides; leaving the state
//   ends the program. The state's list stays under the window and takes the knob: a turn picks the page
//   (/dev/shmem/enginemon/page), a press on "Record a log" goes into it, on "iDrive list" back to the list.
// The choice is in /var/opt/enginemon/start.conf (start=list, start=dashboard), so an update keeps it. A package
// without enginemon-view always opens the list.
//
// ids shared with EngineMon.xml:
//   hmiState 17025  the list and the panel: list 17047 (raListModel 17031, two columns: name, value; press 17011, row
//                   17014), version label (raDataModel 17032), focusEvent 17062
//   hmiState 17070  the full screen: list 17075 (raListModel 17033: the pages; press 17012, row 17013), focusEvent
//                   17060 (also the dev hook: the file /dev/shmem/enginemon/open opens the remembered look)
//   hmiState 17080  the engine log (em_logscreen.hpp) in the stock look: list 17085 (raListModel 17034; press 17015,
//                   row 17016), label (17035), focusEvent 17063
//   hmiState 17090  the engine log on the full screen: list 17095 (the same model; press 17017, row 17018) under the
//                   window, focusEvent 17064
// The first three values of each property go to the log as the car sent them: /dev/shmem/EngineMon-app.log
//
// The right-hand panel (the 540x540 map panel of the mapHmiState, layer 0x600) is drawn by a separate program,
// enginemon-panel, in its own Screen window (surface 0x202). While the screen is shown the plugin keeps
// /dev/shmem/enginemon/panel, writes every changed value to /dev/shmem/enginemon/values ("property<TAB>json" lines,
// at most twice a second) and starts the program if it is not running; on hide it removes the panel file and the
// program ends by itself within 250 ms. Nothing of this runs on the HMI thread but two small file writes.
#include "nbte_plugin.hpp"
#include "nbte_apps.hpp"
#include "nbte_dev.hpp"
#include "nbte_appview.hpp"
#include "em_logscreen.hpp"
#include "em_core.h"

#define EM_APP_VERSION "0.6.0"

namespace {
using em::rowOf;
using em::setCell;

const unsigned kModelList = 17031;
const unsigned kModelVersion = 17032;
const unsigned kActRow = 17011;
const unsigned kEventOpen = 17060;
const unsigned kStateDash = 17070;
const unsigned kModelPages = 17033;
const unsigned kActPagePress = 17012;
const unsigned kActPageRow = 17013;
const unsigned kStateList = 17025;
const unsigned kEventList = 17062;
const unsigned kActValueRow = 17014;
const char* const kConfDir = "/var/opt/enginemon";
const char* const kConfPath = "/var/opt/enginemon/start.conf";
const unsigned kTickMs = 500;                    // list refresh while shown: at most twice a second
const unsigned kLogMs = 1000;                    // the log screen: the recorder writes a row a second
const unsigned kIdleMs = 2000;                   // hidden: only the dev open request is looked at
const char* const kOpenPath = "/dev/shmem/enginemon/open";
const char* const kPanelFlag = "/dev/shmem/enginemon/panel";
const char* const kValuesPath = "/dev/shmem/enginemon/values";
const char* const kPanelPid = "/dev/shmem/enginemon/panel.pid";
const char* const kPagePath = "/dev/shmem/enginemon/page";
const char* const kPageNames[] = {"Drive", "Engine", "Record a log", "iDrive list"};
enum { kPageLog = 2, kPageList = 3, kPages = 4 };  // as in em_dash.h
enum { kRowFull, kRowLog, kFirstValue };         // the list: two rows before the values
const int kMaxItems = 16;
const unsigned kRawCap = 160;

char g_raw[kMaxItems][kRawCap];                  // the last CDS text of each item
unsigned g_seen[kMaxItems];
char g_shownText[kMaxItems][48];                 // what the list shows now, to skip identical updates
bool g_dirty, g_subscribed;
bool g_listShown, g_dashShown, g_logShown, g_logFullShown;
bool g_dashFocus, g_logFullFocus;
bool g_panelOn;
bool g_startFull;                                // the remembered look: true = the full screen
unsigned g_toLog;
int g_valueRow, g_page, g_logRow, g_logFullRow;  // the focused row of each list
int g_viewTicks, g_viewRetries;                  // the full-screen program: since its last start
nbte::AppView g_view = {"/dev/shmem/enginemon", "enginemon-view", "EngineMon", "", false};
nbte::Timer g_tick;
em::LogScreen g_log;
int g_shownLog = -1;                             // what the Record a log row shows now

void storeValue(int item, const bmw::BasicString<unsigned short>& value) {
    char text[kRawCap];
    const unsigned short* w = value.raw();
    unsigned n = 0;
    while (w && w[n] && n + 1 < sizeof text) { text[n] = w[n] < 0x80 ? (char)w[n] : '?'; n++; }
    text[n] = 0;
    if (++g_seen[item] <= 3) nbte::log("CDS %s = '%s'", EM_ITEMS[item].cds, text);
    if (!strcmp(text, g_raw[item])) return;
    memcpy(g_raw[item], text, n + 1);
    g_dirty = true;
}
template <int I> bool onCds(void*, const bmw::BasicString<unsigned short>& value) { storeValue(I, value); return true; }
bool (* const kStubs[kMaxItems])(void*, const bmw::BasicString<unsigned short>&) = {
    &onCds<0>, &onCds<1>, &onCds<2>, &onCds<3>, &onCds<4>, &onCds<5>, &onCds<6>, &onCds<7>,
    &onCds<8>, &onCds<9>, &onCds<10>, &onCds<11>, &onCds<12>, &onCds<13>, &onCds<14>, &onCds<15>};

int itemCount() { return EM_ITEM_COUNT < kMaxItems ? EM_ITEM_COUNT : kMaxItems; }

void subscribe(bmw::PluginApp* app, bool on) {
    if (on == g_subscribed) return;
    for (int i = 0; i < itemCount(); i++) {
        bmw::BasicString<char> name(EM_ITEMS[i].cds);
        if (on) {
            bmw::CdsDelegate d;
            d.object = app;
            d.stub = kStubs[i];
            app->cdsAddPropertyChangedEventHandler(name, 0, d);
        } else {
            app->cdsRemovePropertyChangedEventHandler(name);
        }
    }
    g_subscribed = on;
    nbte::log("CDS %s (%d properties)", on ? "subscribed" : "unsubscribed", itemCount());
}

// Writes all values with one write() of the whole text (rename() does not work in /dev/shmem): the panel reads
// either the old or the new text; a torn read only differs from the next one and is redrawn 250 ms later.
void writeValues() {
    static char text[kMaxItems * (kRawCap + 40)];
    int len = 0;
    for (int i = 0; i < itemCount(); i++) {
        if (!g_raw[i][0]) continue;
        int n = snprintf(text + len, sizeof text - (size_t)len, "%s\t%s\n", EM_ITEMS[i].cds, g_raw[i]);
        if (n < 0 || len + n >= (int)sizeof text) break;
        len += n;
    }
    int fd = open(kValuesPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    if (len) write(fd, text, (size_t)len);
    close(fd);
}

void panel(bool on) {
    if (on == g_panelOn) return;
    g_panelOn = on;
    if (!on) { unlink(kPanelFlag); return; }
    int fd = open(kPanelFlag, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) close(fd);
    writeValues();
    if (!em::runningPid(kPanelPid)) em::startProgram("enginemon-panel");
}

// Rebuilds the two-column table when a row's text differs from what is shown.
void showList(bmw::PluginApp* app, bool force) {
    bool changed = force;
    char value[kMaxItems][48];
    for (int i = 0; i < itemCount(); i++) {
        em_format(i, g_raw[i], value[i], sizeof value[i]);
        if (strcmp(value[i], g_shownText[i])) changed = true;
    }
    g_dirty = false;
    const int logging = g_log.recording();
    if (g_shownLog != logging) changed = true;
    if (!changed) return;
    bmw::Map<unsigned, bmw::Variant> cells[2];
    for (int i = 0; i < itemCount(); i++) {
        setCell(cells[0], (unsigned)(kFirstValue + i), EM_ITEMS[i].label);
        setCell(cells[1], (unsigned)(kFirstValue + i), value[i]);
        memcpy(g_shownText[i], value[i], sizeof g_shownText[i]);
    }
    setCell(cells[0], (unsigned)kRowFull, "Open full screen");
    setCell(cells[1], (unsigned)kRowFull, "");
    setCell(cells[0], (unsigned)kRowLog, "Record a log");
    setCell(cells[1], (unsigned)kRowLog, logging ? "recording" : "");
    g_shownLog = logging;
    bmw::DataTableBase table(cells, 2);
    app->updateModel(kModelList, table);
}

void loadStart() {
    char text[64];
    em::readFile(kConfPath, text, sizeof text);
    g_startFull = strstr(text, "start=dashboard") != 0;
}

void fillPages(bmw::PluginApp* app, unsigned rows) {
    bmw::Map<unsigned, bmw::Variant> cells;
    for (unsigned i = 0; i < rows; i++) setCell(cells, i, kPageNames[i]);
    bmw::DataTableBase table(&cells, 1);
    app->updateModel(kModelPages, table);
}

// Goes to one of the two looks and remembers it.
void choose(bool full) {
    if (full && !g_view.find()) { nbte::log("enginemon-view is not in the package"); return; }
    g_startFull = full;
    mkdir(kConfDir, 0755);
    if (!em::writeFile(kConfPath, full ? "start=dashboard\n" : "start=list\n"))
        nbte::log("start screen: cannot write %s", kConfPath);
    nbte::log("start screen: %s", full ? "dashboard" : "list");
    // The HMI keeps the focused row of a list. Cut to its first row, the page list opens on "Drive" the next time and
    // not on "iDrive list", where this press was.
    fillPages(nbte::app(), full ? kPages : 1);
    g_page = 0;
    nbte::app()->triggerEvent(full ? kEventOpen : kEventList);
}

// The remembered look; the list when the package has no full-screen program.
void openStart() {
    loadStart();
    bmw::PluginApp* app = nbte::app();
    if (!app) return;
    const bool full = g_startFull && g_view.find();
    nbte::log("open: %s", full ? "dashboard" : "list");
    app->triggerEvent(full ? kEventOpen : kEventList);
}

// Where the knob is, for enginemon-view.
void writeWhere() {
    static char last[48];
    char line[48], row[16] = "";
    if (g_logFullShown) snprintf(row, sizeof row, " row %d", g_logFullRow);
    snprintf(line, sizeof line, "page %d%s rec %d\n", g_logFullShown ? kPageLog : g_page, row, (int)g_log.recording());
    if (!strcmp(line, last) && access(kPagePath, F_OK) == 0) return;
    memcpy(last, line, sizeof last);
    em::writeFile(kPagePath, line);
}

bool valuesShown() { return g_listShown || g_dashShown; }
bool logRowsShown() { return g_logShown || g_logFullShown || (g_dashShown && g_page == kPageLog); }

// A popup takes the focus and hides the window. On the way into our own log the window stays, or the page list under
// it would show for a moment; g_toLog is the ticks left for that.
void focusChanged() {
    const bool on = g_dashFocus || g_logFullFocus;
    if (g_logFullFocus) g_toLog = 0;
    if (on || !g_toLog) g_view.focus(on);
}

// The program may have seen its run file gone between two of our screens and ended: it is started again.
void keepView() {
    if (!g_view.isShown || ++g_viewTicks < 4 || g_viewRetries > 2) return;
    g_viewTicks = 0;
    if (g_view.pid()) return;
    g_viewRetries++;
    g_view.start();
}

void tick();
void setTick() {
    g_tick.start(nbte::app(), valuesShown() || g_logFullShown ? kTickMs : g_logShown ? kLogMs : kIdleMs, &tick);
}

void tick() {
    bmw::PluginApp* app = nbte::app();
    if (nbte::requested(kOpenPath)) openStart();
    if (valuesShown() && g_dirty) {
        writeValues();
        g_dirty = false;
        if (g_listShown) showList(app, false);
    }
    if (g_listShown && g_shownLog != (int)g_log.recording()) showList(app, false);
    if (logRowsShown()) g_log.show(app, false);
    if (g_view.isShown) { writeWhere(); keepView(); }
    if (g_toLog && !--g_toLog) focusChanged();
    setTick();
}

// Every shown or hidden call ends here. The HMI may keep a screen shown under the one it opened, so what runs
// depends on all of them. Subscribed while values are shown: the first CDS call then carries the current value.
void screensChanged() {
    panel(g_listShown && !g_dashShown && !g_logShown && !g_logFullShown);
    const bool full = g_dashShown || g_logFullShown;
    if (full) writeWhere();
    if (full != g_view.isShown) {
        if (full) writeValues();
        g_viewTicks = g_viewRetries = 0;
        g_view.shown(full);
    }
    subscribe(nbte::app(), valuesShown());
    setTick();
}

void onListShown(bool shown) {
    g_listShown = shown;
    if (shown) showList(nbte::app(), true);
    screensChanged();
}
void onDashShown(bool shown) {
    g_dashShown = shown;
    if (shown) fillPages(nbte::app(), kPages);
    screensChanged();
}
void onLogShown(bool shown) {
    g_logShown = shown;
    if (shown) g_log.show(nbte::app(), true);
    screensChanged();
}
void onLogFullShown(bool shown) {
    g_logFullShown = shown;
    if (shown) g_log.show(nbte::app(), true);
    screensChanged();
}
void onDashFocus(bool on) { g_dashFocus = on; focusChanged(); }
void onLogFullFocus(bool on) { g_logFullFocus = on; focusChanged(); }

void setRow(int& row, const bmw::Parcel& p) {
    const int now = rowOf(p);
    if (now >= 0) row = now;
}
bool onValueRow(const bmw::Parcel& p) { setRow(g_valueRow, p); return true; }
bool onLogRow(const bmw::Parcel& p) { setRow(g_logRow, p); return true; }
bool onLogFullRow(const bmw::Parcel& p) { setRow(g_logFullRow, p); writeWhere(); return true; }
bool onPageRow(const bmw::Parcel& p) {
    setRow(g_page, p);
    if (g_page == kPageLog) g_log.show(nbte::app(), false);
    writeWhere();
    return true;
}

bool onLogPress(const bmw::Parcel&) { g_log.press(nbte::app(), g_logRow); return true; }
bool onLogFullPress(const bmw::Parcel&) {
    g_log.press(nbte::app(), g_logFullRow);
    writeWhere();
    return true;
}
bool onRow(const bmw::Parcel&) {
    if (g_valueRow == kRowFull) choose(true);
    else if (g_valueRow == kRowLog) nbte::app()->triggerEvent(em::kEventLog);
    return true;
}
bool onPagePress(const bmw::Parcel&) {
    if (g_page == kPageLog) {
        g_toLog = 4;
        nbte::app()->triggerEvent(em::kEventLogFull);
    } else if (g_page == kPageList) choose(false);
    return true;
}

bool start(bmw::PluginApp* app) {
    mkdir("/dev/shmem/enginemon", 0777);
    nbte::onAction(app, kActRow, &onRow);
    nbte::onAction(app, kActValueRow, &onValueRow);
    nbte::onScreen(app, kStateList, bmw::kHandlerShown, &onListShown);
    loadStart();
    nbte::onScreen(app, kStateDash, bmw::kHandlerShown, &onDashShown);
    nbte::onScreen(app, kStateDash, bmw::kHandlerFocus, &onDashFocus);
    nbte::onAction(app, kActPageRow, &onPageRow);
    nbte::onAction(app, kActPagePress, &onPagePress);
    nbte::onScreen(app, em::kStateLog, bmw::kHandlerShown, &onLogShown);
    nbte::onAction(app, em::kActLogRow, &onLogRow);
    nbte::onAction(app, em::kActLogPress, &onLogPress);
    nbte::onScreen(app, em::kStateLogFull, bmw::kHandlerShown, &onLogFullShown);
    nbte::onScreen(app, em::kStateLogFull, bmw::kHandlerFocus, &onLogFullFocus);
    nbte::onAction(app, em::kActLogFullRow, &onLogFullRow);
    nbte::onAction(app, em::kActLogFullPress, &onLogFullPress);
    g_log.init(app);
    fillPages(app, kPages);
    app->updateModel(kModelVersion, "EngineMon " EM_APP_VERSION);
    showList(app, true);
    g_tick.start(app, kIdleMs, &tick);
    nbte::log("EngineMon " EM_APP_VERSION " started");
    return true;
}

void finalize(bmw::PluginApp* app) {
    g_tick.stop();
    subscribe(app, false);
    panel(false);
    g_view.shown(false);
}

} // namespace

// The Apps list opens the remembered look (in place of NBTE_OPEN_SCREEN, which has one fixed event).
extern "C" __attribute__((visibility("default"))) void nbte_open_screen() { openStart(); }
NBTE_PLUGIN("EngineMon", &start, &finalize)
