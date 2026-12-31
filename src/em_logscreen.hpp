// em_logscreen.hpp - the "Record a log" screen: start and stop, a marker, sending, the kit "General engine logs" and a
// tick on every value. It has two looks with the same rows and presses: the stock list (hmiState 17080) and the full
// screen (17090), which enginemon-view draws from /dev/shmem/enginemon/log.rows. The recording itself is a separate
// program, enginemon-log (log_main.c): it goes on when this screen is left. The two talk through
// /dev/shmem/enginemon/log.* (see log_main.c).
//
// Send only moves the finished files to logs/send: App Installer takes them from there to the owner's account.
#pragma once
#include "em_plugin.hpp"
extern "C" {
#include "em_log.h"
#include "em_files.h"
}

namespace em {

const unsigned kStateLog = 17080;
const unsigned kModelLog = 17034;
const unsigned kModelLogInfo = 17035;
const unsigned kActLogPress = 17015;
const unsigned kActLogRow = 17016;
const unsigned kEventLog = 17063;
const unsigned kStateLogFull = 17090;
const unsigned kActLogFullPress = 17017;
const unsigned kActLogFullRow = 17018;
const unsigned kEventLogFull = 17064;

const char* const kLogConf = "/var/opt/enginemon/log.conf";
const char* const kLogRun = "/dev/shmem/enginemon/log.run";
const char* const kLogMark = "/dev/shmem/enginemon/log.mark";
const char* const kLogStatus = "/dev/shmem/enginemon/log.status";
const char* const kLogValues = "/dev/shmem/enginemon/log.values";
const char* const kLogRows = "/dev/shmem/enginemon/log.rows";
const char* const kLogPid = "/dev/shmem/enginemon/log.pid";

enum { kRowStart, kRowMark, kRowSend, kRowKit, kFirstParam };

class LogScreen {
public:
    void init(bmw::PluginApp* app) {
        char text[1024];
        readFile(kLogConf, text, sizeof text);
        if (!eml_parse(text, chosen_)) eml_choose_kit(chosen_);
        chosen_[0] = 1;                          // engine speed ties the log to the engine: always recorded
        show(app, true);
    }
    bool recording() const { return access(kLogRun, F_OK) == 0 && runningPid(kLogPid); }

    void press(bmw::PluginApp* app, int row) {
        const bool on = recording();
        if (row == kRowStart) on ? (void)unlink(kLogRun) : begin();
        else if (row == kRowMark && on) mark();
        else if (row == kRowSend) nbte::log("log: %d to send", emf_send(EMF_DIR, on ? field("file") : ""));
        else if (row == kRowKit && !on) { eml_choose_kit(chosen_); save(); }
        else if (row > kFirstParam && row < kFirstParam + EML_COUNT && !on) {
            chosen_[row - kFirstParam] ^= 1;
            save();
        }
        show(app, true);
    }

    // Once a second while shown; the table goes to the HMI only when a text differs.
    void show(bmw::PluginApp* app, bool force) {
        static char now[kFirstParam + EML_MAX][2][64];
        memset(now, 0, sizeof now);
        const bool on = recording();
        readFile(kLogStatus, status_, sizeof status_);
        readFile(kLogValues, values_, sizeof values_);
        EmfCount files;
        emf_count(EMF_DIR, on ? field("file") : "", &files);
        const int rows = kFirstParam + EML_COUNT;
        set(now[kRowStart], on ? "Stop recording" : "Start recording", "");
        startText(now[kRowStart][1], sizeof now[0][1], on);
        set(now[kRowMark], "Set marker", on ? field("marks") : "while recording");
        set(now[kRowSend], "Send to nbte.online", "no logs yet");
        if (files.fresh) snprintf(now[kRowSend][1], sizeof now[0][1], "%d new", files.fresh);
        else if (files.waiting)
            snprintf(now[kRowSend][1], sizeof now[0][1], "%d waiting for App Installer", files.waiting);
        else if (files.sent) snprintf(now[kRowSend][1], sizeof now[0][1], "all sent");
        set(now[kRowKit], EML_KIT_NAME, "");
        int n = 0, kit = 0;
        for (int i = 0; i < EML_COUNT; i++) { n += chosen_[i] && EML_PARAMS[i].kit; kit += EML_PARAMS[i].kit; }
        snprintf(now[kRowKit][1], sizeof now[0][1], eml_is_kit(chosen_) ? "selected" : "%d of %d selected", n, kit);
        for (int i = 0; i < EML_COUNT; i++) {
            const EmlParam& p = EML_PARAMS[i];
            snprintf(now[kFirstParam + i][0], sizeof now[0][0], "%s%s", chosen_[i] ? "[x] " : "[  ] ", p.label);
            char value[32] = "";
            if (on && chosen_[i]) liveValue(p.key, value, sizeof value);
            const bool number = value[0] == '-' || (value[0] >= '0' && value[0] <= '9');
            snprintf(now[kFirstParam + i][1], sizeof now[0][1], "%s%s%s", value,
                     number && p.unit[0] ? " " : "", number ? p.unit : "");
        }
        if (!force && !memcmp(now, shown_, sizeof now)) return;
        memcpy(shown_, now, sizeof now);
        bmw::Map<unsigned, bmw::Variant> cells[2];
        for (int i = 0; i < rows; i++) for (int c = 0; c < 2; c++) setCell(cells[c], (unsigned)i, now[i][c]);
        bmw::DataTableBase table(cells, 2);
        app->updateModel(kModelLog, table);
        char info[96] = "";
        const int missing = (int)strtol(field("refused"), 0, 10) + (int)strtol(field("silent"), 0, 10)
                            + (int)strtol(field("unknown"), 0, 10);
        if (on && field("unit")[0] > '-') {                  // one narrow line under the list
            size_t n = (size_t)snprintf(info, sizeof info, "%s", field("unit"));
            if (field("faults")[0] > '-')
                n += (size_t)snprintf(info + n, sizeof info - n, ", fault codes: %s", field("faults"));
            if (missing) snprintf(info + n, sizeof info - n, ", missing: %d", missing);
        }
        app->updateModel(kModelLogInfo, info);
        writeRows(now, rows, info);
    }

private:
    // For enginemon-view: the status line, then "name<TAB>value" lines, one write() like the values file.
    static void writeRows(char (*now)[2][64], int rows, const char* info) {
        static char text[(kFirstParam + EML_MAX) * 128 + 100];
        int len = snprintf(text, sizeof text, "%s\n", info);
        for (int i = 0; i < rows; i++)
            len += snprintf(text + len, sizeof text - (size_t)len, "%s\t%s\n", now[i][0], now[i][1]);
        writeFile(kLogRows, text);
    }
    static void set(char (*row)[64], const char* name, const char* value) {
        snprintf(row[0], 64, "%s", name);
        snprintf(row[1], 64, "%s", value);
    }
    void begin() {
        if (runningPid(kLogPid)) return;                     // the last one is still closing its file
        mkdir("/var/opt/enginemon", 0755);
        save();
        unlink(kLogStatus);
        unlink(kLogValues);
        writeFile(kLogMark, "0\n");
        if (!writeFile(kLogRun, "") || !startProgram("enginemon-log")) unlink(kLogRun);
    }
    void mark() {
        char text[16];
        readFile(kLogMark, text, sizeof text);               // the HMI may have restarted since the last one
        snprintf(text, sizeof text, "%ld\n", strtol(text, 0, 10) + 1);
        writeFile(kLogMark, text);
    }
    void save() {
        char text[1024];
        if (eml_print(chosen_, text, sizeof text) < 0 || !writeFile(kLogConf, text))
            nbte::log("log: cannot write %s", kLogConf);
    }
    void startText(char* out, int cap, bool on) {
        char clock[16];
        eml_clock((unsigned long)strtol(field("seconds"), 0, 10), clock, sizeof clock);
        char rows[16], why[64];
        snprintf(rows, sizeof rows, "%s", field("rows"));
        snprintf(why, sizeof why, "%s", field("why"));
        if (on && strcmp(field("state"), "recording"))
            snprintf(out, (size_t)cap, "connecting%s%s", why[0] ? ": " : "", why);
        else if (on) snprintf(out, (size_t)cap, "%s, %s rows", clock, rows);
        else if (why[0]) snprintf(out, (size_t)cap, "%s", why);
        else if (strtol(rows, 0, 10)) snprintf(out, (size_t)cap, "saved: %s, %s rows", clock, rows);
    }
    // the value of a key=value line of the status, "" when it is not there; valid until the next but three call
    const char* field(const char* key) {
        static char out[4][64];
        static int turn;
        char* text = out[turn = (turn + 1) & 3];
        const int len = (int)strlen(key);
        text[0] = 0;
        for (const char* p = status_; p && *p; p = strchr(p, '\n'), p = p ? p + 1 : 0)
            if (!strncmp(p, key, (size_t)len) && p[len] == '=') return copyLine(p + len + 1, text, 64);
        return text;
    }
    void liveValue(const char* key, char* out, int cap) {
        const int len = (int)strlen(key);
        for (const char* p = values_; p && *p; p = strchr(p, '\n'), p = p ? p + 1 : 0)
            if (!strncmp(p, key, (size_t)len) && p[len] == '\t') { copyLine(p + len + 1, out, cap); return; }
    }
    static const char* copyLine(const char* from, char* out, int cap) {
        int n = 0;
        while (from[n] && from[n] != '\n' && n + 1 < cap) { out[n] = from[n]; n++; }
        out[n] = 0;
        return out;
    }

    uint8_t chosen_[EML_MAX] = {};
    char status_[600] = "", values_[2048] = "";
    char shown_[kFirstParam + EML_MAX][2][64] = {};
};

} // namespace em
