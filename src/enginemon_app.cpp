// enginemon_app.cpp - libEngineMon.so: "Engine Monitor" screen in iDrive (My Vehicle > Apps) for NBT Evo.
//
// The head unit already knows the engine data: the HMI's Car Data Service (CDS) sends it to any plugin that asks.
// This plugin asks only while its screen is shown and stops asking when it is hidden, so a closed Engine Monitor
// costs the head unit nothing. While shown, the CDS calls only store the JSON text (no drawing on the HMI thread);
// a 500 ms timer rebuilds the list once, and only if a value changed. No daemon, no diagnostic requests, read only.
// Diagnostic reads happen only in the engine log, and only while the owner records one (em_logscreen.hpp).
//
// The entry opens the dashboard (NBT-218): an ordinary hmiState whose title bar stays the HMI's, and a program,
// enginemon-view, that draws everything below it in its own window while the state has the focus (nbte_appview.hpp:
// /dev/shmem/enginemon/view). A popup or a notification takes the focus and the window hides; leaving the state ends
// the program. The state's list stays under the window and takes the knob: a turn picks the page
// (/dev/shmem/enginemon/page), a press opens the details screen (the list and the panel below).
//
// The start screen is the owner's choice (NBT-220), kept in /var/opt/enginemon/start.conf so an update keeps it:
// the dashboard (default) or the list alone (mapHmiState 17025, Back leaves the app). The last row of the list,
// "Start screen", switches it; from the list alone a switch to Dashboard also opens the dashboard. A package without
// enginemon-view always opens the list.
//
// ids shared with EngineMon.xml:
//   hmiState 17070  the dashboard: list 17075 (raListModel 17033: Drive, Engine; press 17012, row 17013)
//   focusEvent 17061 shows the details (hmiState 17020) from the dashboard
//   hmiState 17020  list 17045 (raListModel 17031, two columns: name, value; press action 17011 does nothing),
//                   version label (raDataModel 17032)
//   focusEvent 17060 shows hmiState 17070 (the Apps list, and the dev hook: the file /dev/shmem/enginemon/open)
//   focusEvent 17062 shows hmiState 17025, the list alone (list 17047, same models); selectAction 17014 of both
//                   value lists gives the focused row
//   hmiState 17080  the engine log (em_logscreen.hpp), opened by the row "Record a log" of the value lists: list 17085
//                   (raListModel 17034; press 17015, row 17016), label (17035), focusEvent 17063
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

#define EM_APP_VERSION "0.5.0"

namespace {
using em::rowOf;
using em::setCell;

const unsigned kStateMain = 17020;
const unsigned kModelList = 17031;
const unsigned kModelVersion = 17032;
const unsigned kActRow = 17011;
const unsigned kEventOpen = 17060;
const unsigned kStateDash = 17070;
const unsigned kModelPages = 17033;
const unsigned kActPagePress = 17012;
const unsigned kActPageRow = 17013;
const unsigned kEventDetails = 17061;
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
const char* const kPageNames[] = {"Drive", "Engine"};
const int kMaxItems = 16;
const unsigned kRawCap = 160;

char g_raw[kMaxItems][kRawCap];                  // the last CDS text of each item
unsigned g_seen[kMaxItems];
char g_shownText[kMaxItems][48];                 // what the list shows now, to skip identical updates
bool g_dirty, g_subscribed, g_shown;          // g_shown: the details screen
bool g_dashShown;
bool g_detailsShown, g_listShown;                // the details (17020) and the list alone (17025)
bool g_startList;                                // the owner's start screen: true = the list alone
int g_valueRow = -1;                             // focused row of the value list
int g_shownStart = -1;                           // what the Start screen row shows now
nbte::AppView g_view = {"/dev/shmem/enginemon", "enginemon-view", "EngineMon", "", false};
nbte::Timer g_tick;
em::LogScreen g_log;
bool g_logShown;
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
int rowLog() { return itemCount(); }             // the two rows after the values
int rowStart() { return itemCount() + 1; }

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
    if (g_shownStart != (int)g_startList || g_shownLog != logging) changed = true;
    if (!changed) return;
    bmw::Map<unsigned, bmw::Variant> cells[2];
    for (int i = 0; i < itemCount(); i++) {
        setCell(cells[0], (unsigned)i, EM_ITEMS[i].label);
        setCell(cells[1], (unsigned)i, value[i]);
        memcpy(g_shownText[i], value[i], sizeof g_shownText[i]);
    }
    setCell(cells[0], (unsigned)rowLog(), "Record a log");
    setCell(cells[1], (unsigned)rowLog(), logging ? "recording" : "");
    g_shownLog = logging;
    setCell(cells[0], (unsigned)rowStart(), "Start screen");
    setCell(cells[1], (unsigned)rowStart(), g_startList ? "List" : "Dashboard");
    g_shownStart = (int)g_startList;
    bmw::DataTableBase table(cells, 2);
    app->updateModel(kModelList, table);
}

void loadStart() {
    char buf[64];
    int fd = open(kConfPath, O_RDONLY);
    int n = fd < 0 ? 0 : (int)read(fd, buf, sizeof buf - 1);
    if (fd >= 0) close(fd);
    buf[n > 0 ? n : 0] = 0;
    g_startList = strstr(buf, "start=list") != 0;
}

void saveStart() {
    mkdir(kConfDir, 0755);
    const char* line = g_startList ? "start=list\n" : "start=dashboard\n";
    int fd = open(kConfPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { nbte::log("start screen: cannot write %s", kConfPath); return; }
    write(fd, line, strlen(line));
    close(fd);
}

// The owner's start screen; the list when the package has no dashboard program.
void openStart() {
    bmw::PluginApp* app = nbte::app();
    if (!app) return;
    const bool list = g_startList || !g_view.find();
    nbte::log("open: %s", list ? "list" : "dashboard");
    app->triggerEvent(list ? kEventList : kEventOpen);
}

void tick() {
    bmw::PluginApp* app = nbte::app();
    if (nbte::requested(kOpenPath)) openStart();
    if ((g_shown || g_dashShown) && g_dirty) {
        writeValues();
        if (g_shown) showList(app, false);
        else g_dirty = false;
    }
    if (g_shown && !g_logShown && g_shownLog != (int)g_log.recording()) showList(app, false);
    if (g_logShown) g_log.show(app, false);
    g_tick.start(app, g_shown || g_dashShown ? kTickMs : g_logShown ? kLogMs : kIdleMs, &tick);
}

// Subscribed while either screen is shown: going from the dashboard to the details keeps the values.
void screensChanged() {
    bmw::PluginApp* app = nbte::app();
    const bool any = g_shown || g_dashShown;
    subscribe(app, any);                         // the first CDS call after subscribing carries the current value
    g_tick.start(app, any ? kTickMs : g_logShown ? kLogMs : kIdleMs, &tick);
}

void onLogShown(bool shown) {
    g_logShown = shown;
    if (g_shown) panel(!shown);                  // the value list stays open under the log screen, its panel must not
    if (shown) g_log.show(nbte::app(), true);
    screensChanged();
}
bool onLogRow(const bmw::Parcel& p) { g_log.row(rowOf(p)); return true; }
bool onLogPress(const bmw::Parcel&) { g_log.press(nbte::app()); return true; }

// The details and the list alone share the list model and the panel: on while either is shown.
void valueScreensChanged() {
    const bool any = g_detailsShown || g_listShown;
    if (any && !g_shown) showList(nbte::app(), true);
    if (any != g_shown) panel(any && !g_logShown);
    g_shown = any;
    screensChanged();
}
void onShown(bool shown) { g_detailsShown = shown; valueScreensChanged(); }
void onListShown(bool shown) { g_listShown = shown; valueScreensChanged(); }

void writePage(int page) {
    char line[16];
    int n = snprintf(line, sizeof line, "page %d\n", page);
    int fd = open(kPagePath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    write(fd, line, (size_t)n);
    close(fd);
}

void fillPages(bmw::PluginApp* app) {
    bmw::Map<unsigned, bmw::Variant> cells;
    for (unsigned i = 0; i < sizeof kPageNames / sizeof kPageNames[0]; i++) setCell(cells, i, kPageNames[i]);
    bmw::DataTableBase table(&cells, 1);
    app->updateModel(kModelPages, table);
}

void onDashShown(bool shown) {
    g_dashShown = shown;
    if (shown) { writePage(0); writeValues(); }   // the list opens on row 0
    g_view.shown(shown);
    screensChanged();
}
void onDashFocus(bool on) { g_view.focus(on); }

bool onPageRow(const bmw::Parcel& p) {
    const int row = rowOf(p);
    if (row >= 0) writePage(row);
    return true;
}
bool onValueRow(const bmw::Parcel& p) { g_valueRow = rowOf(p); return true; }
bool onPagePress(const bmw::Parcel&) { nbte::app()->triggerEvent(kEventDetails); return true; }

// A press on the Start screen row switches it; from the list alone, Dashboard opens the dashboard at once.
bool onRow(const bmw::Parcel&) {
    if (g_valueRow == rowLog()) nbte::app()->triggerEvent(em::kEventLog);
    if (g_valueRow != rowStart()) return true;
    g_startList = !g_startList;
    saveStart();
    nbte::log("start screen: %s", g_startList ? "list" : "dashboard");
    showList(nbte::app(), true);
    if (g_listShown && !g_startList && g_view.find()) nbte::app()->triggerEvent(kEventOpen);
    return true;
}

bool start(bmw::PluginApp* app) {
    mkdir("/dev/shmem/enginemon", 0777);
    nbte::onScreen(app, kStateMain, bmw::kHandlerShown, &onShown);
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
    g_log.init(app);
    fillPages(app);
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

// The Apps list opens the owner's start screen (in place of NBTE_OPEN_SCREEN, which has one fixed event).
extern "C" __attribute__((visibility("default"))) void nbte_open_screen() { openStart(); }
NBTE_PLUGIN("EngineMon", &start, &finalize)
