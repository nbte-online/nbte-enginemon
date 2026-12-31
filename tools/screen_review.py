#!/usr/bin/env python3
"""screen_review - the EngineMon screens in the emulator on one picture: the list, the full screen's pages and its log.

Emulator only. UiLab opens the app by its plugin name. The numbers are the emulator's own car data,
so set none while this runs.

  screen_review.py                 the sheet in work/enginemon-screen.png
  screen_review.py --out FILE.png
  screen_review.py --check GOLDEN.png   compare with an earlier sheet; exit status 1 and the new one in work/
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "vendor"))

from nbte.emu import guest, screens                                           # noqa: E402

PAGES = [
    ("iDrive list", ("app", "EngineMon"), (screens.TOP,)),
    ("full screen, page Drive", None, ("key:ret", screens.TOP)),
    ("full screen, page Engine", None, ("wheel:down",)),
    ("full screen, the log", None, ("wheel:down", "key:ret")),
]

# As on a new install: the list first, no log from an earlier try in the picture.
FRESH = "rm -f /var/opt/enginemon/start.conf /dev/shmem/enginemon/log.status"

if __name__ == "__main__":
    guest.ssh(FRESH, capture=True)
    screens.menu_review_main(sys.argv[1:], PAGES, "enginemon-screen", os.path.join(ROOT, "work"))
