/* em_files.h - where the engine logs live and how they move:
 *   <dir>/x.csv        recorded, stays in the car
 *   <dir>/send/x.csv   the owner pressed Send: App Installer may hand it to the owner's nbte.online account
 *   <dir>/sent/x.csv   the site has the whole file (App Installer moves it here) */
#ifndef EM_FILES_H
#define EM_FILES_H

#define EMF_DIR "/var/opt/enginemon/logs"
#define EMF_KEEP_NEW 20                  /* the newest logs that were not sent */
#define EMF_KEEP_SENT 10                 /* the newest that were */

typedef struct { int fresh, waiting, sent; } EmfCount;

void emf_count(const char *dir, const char *active, EmfCount *c);   /* active: the file being written, or "" */
int emf_send(const char *dir, const char *active);     /* moves the fresh ones to send/, returns how many */
void emf_trim(const char *dir);                                     /* removes the oldest above the limits */
int emf_name_ok(const char *name);

#endif
