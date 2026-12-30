// em_plugin.hpp - what both parts of the Engine Monitor plugin use: table cells, list rows, small files, and the
// app's own programs (find, is it running, start).
#pragma once
#include "nbte_plugin.hpp"

namespace em {

inline void setCell(bmw::Map<unsigned, bmw::Variant>& column, unsigned row, const char* text) {
    bmw::Variant& cell = column[row];
    delete cell.m_obj;
    cell.m_obj = new bmw::Variant::ObjectContainer<bmw::BasicString<char> >(bmw::BasicString<char>(text));
}

// selectAction: the action id, then the row as a big-endian int32; -1 when the parcel is too short.
inline int rowOf(const bmw::Parcel& p) {
    const unsigned char* d = (const unsigned char*)p.getRawData();
    if (p.size() < 6) return -1;
    const unsigned n = p.size();
    return (int)((unsigned)d[n - 4] << 24 | (unsigned)d[n - 3] << 16 | (unsigned)d[n - 2] << 8 | d[n - 1]);
}

inline int readFile(const char* path, char* buf, int cap) {
    int fd = open(path, O_RDONLY);
    int n = fd < 0 ? 0 : (int)read(fd, buf, (size_t)cap - 1);
    if (fd >= 0) close(fd);
    buf[n > 0 ? n : 0] = 0;
    return n > 0 ? n : 0;
}

inline bool writeFile(const char* path, const char* text) {
    const int len = (int)strlen(text);
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    const bool ok = !len || (int)write(fd, text, (size_t)len) == len;
    close(fd);
    return ok;
}

// A program next to the plugin binary; false when this package has none.
inline bool findProgram(const char* name, char* path, int cap) {
    static const char* const dirs[] = {"/var/opt/hmi/data/ID5/Plugins/EngineMon",
                                       "/opt/hmi/ID5/data/rw/Plugins/EngineMon",
                                       "/opt/hmi/ID5/data/ro/Plugins/EngineMon", 0};
    for (int i = 0; dirs[i]; i++) {
        snprintf(path, (size_t)cap, "%s/%s", dirs[i], name);
        if (access(path, F_OK) == 0) return true;
    }
    path[0] = 0;
    return false;
}

inline int runningPid(const char* pidFile) {
    char buf[16];
    readFile(pidFile, buf, sizeof buf);
    int pid = (int)strtol(buf, 0, 10);
    return pid > 0 && kill(pid, 0) == 0 ? pid : 0;
}

// Starts a program directly (no shell): stdio on /dev/null, own process group, default signals.
inline bool startProgram(const char* name) {
    char path[240];
    if (!findProgram(name, path, sizeof path)) { nbte::log("%s is not in the package", name); return false; }
    int nullfd = open("/dev/null", O_RDWR);
    if (nullfd < 0) return false;
    int fdmap[3] = {nullfd, nullfd, nullfd};
    struct qm_inheritance inh;
    memset(&inh, 0, sizeof inh);
    inh.flags = QM_SPAWN_SETGROUP | QM_SPAWN_SETSIGDEF | QM_SPAWN_SETSIGMASK;
    inh.pgroup = QM_SPAWN_NEWPGROUP;
    inh.sigdefault[0] = inh.sigdefault[1] = ~0ul;
    char arg0[40];
    snprintf(arg0, sizeof arg0, "%s", name);
    char* argv[] = {arg0, 0};
    char env0[] = "PATH=/proc/boot:/bin:/usr/bin:/sbin:/usr/sbin";
    char env1[] = "LD_LIBRARY_PATH=/proc/boot:/lib:/usr/lib:/opt/hmi/lib";
    static char env2[200];
    char* envp[] = {env0, env1, 0, 0};
    const char* screenLib = getenv("BDFS_SCREEN_LIB");      // the emulator's Screen stand-in
    if (screenLib && strlen(screenLib) < sizeof env2 - 17) {
        snprintf(env2, sizeof env2, "BDFS_SCREEN_LIB=%s", screenLib);
        envp[2] = env2;
    }
    int pid = spawn(path, 3, fdmap, &inh, argv, envp);
    int err = qm_errno;
    close(nullfd);
    nbte::log("spawn(%s) -> %d errno %d", path, pid, pid > 0 ? 0 : err);
    return pid > 0;
}

} // namespace em
