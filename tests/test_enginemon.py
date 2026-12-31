"""Engine Monitor tests on the host (no car, no QNX toolchain):

  * the C core (src/em_core.c): JSON numbers and the value column of each row (tests/test_core.c)
  * the right-hand panel (src/em_panel.c): parsing the values file and drawing (tests/test_panel.c)
  * the dashboard (src/em_dash.c): values, pages, drawing at both HMI sizes (tests/test_dash.c)
  * the look of the dashboard in every state (gallery.json) is that of docs/img/enginemon-states.png
  * the screen description: every id the plugin uses is in res/EngineMon.xml, the main screen is a map screen

Run: python3 tools/test.py EngineMon
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
CFLAGS = ["-std=c11", "-D_DEFAULT_SOURCE", "-D_DARWIN_C_SOURCE", "-Wall", "-Wextra", "-Werror",
          "-I", os.path.join(APP, "vendor", "nbte", "c"), "-I", os.path.join(APP, "src")]


class CoreTest(unittest.TestCase):
    def test_core(self):
        if not shutil.which("cc"):
            self.skipTest("no C compiler")
        with tempfile.TemporaryDirectory(prefix="enginemon-test-") as tmp:
            binary = os.path.join(tmp, "core")
            subprocess.run(["cc", *CFLAGS, os.path.join(APP, "tests", "test_core.c"),
                            os.path.join(APP, "src", "em_core.c"), "-o", binary], check=True)
            out = subprocess.run([binary], check=True, capture_output=True, text=True).stdout
        self.assertIn("em_core ok", out)

    def test_panel(self):
        if not shutil.which("cc"):
            self.skipTest("no C compiler")
        with tempfile.TemporaryDirectory(prefix="enginemon-test-") as tmp:
            binary, png = os.path.join(tmp, "panel"), os.path.join(tmp, "panel.png")
            sources = [os.path.join(APP, "tests", "test_panel.c"), os.path.join(APP, "src", "em_panel.c"),
                       os.path.join(APP, "src", "em_core.c"), os.path.join(APP, "vendor", "nbte", "c", "nbte_draw.c")]
            subprocess.run(["cc", *CFLAGS, *sources, "-o", binary], check=True)
            out = subprocess.run([binary, png], check=True, capture_output=True, text=True).stdout
            with open(png, "rb") as f:
                self.assertEqual(f.read(8), b"\x89PNG\r\n\x1a\n")
        self.assertIn("em_panel ok", out)

    def test_dash(self):
        if not shutil.which("cc"):
            self.skipTest("no C compiler")
        with tempfile.TemporaryDirectory(prefix="enginemon-test-") as tmp:
            binary = os.path.join(tmp, "dash")
            sources = [os.path.join(APP, "tests", "test_dash.c")]
            sources += [os.path.join(APP, "src", name) for name in ("em_dash.c", "em_panel.c", "em_core.c")]
            sources += [os.path.join(APP, "vendor", "nbte", "c", name) for name in ("nbte_draw.c", "nbte_ttf.c")]
            subprocess.run(["cc", *CFLAGS, *sources, "-o", binary], check=True)
            out = subprocess.run([binary, tmp], check=True, capture_output=True, text=True).stdout
            for name in ("dash-drive.png", "dash-engine.png", "dash-log.png", "dash-list.png"):
                with open(os.path.join(tmp, name), "rb") as f:
                    self.assertEqual(f.read(8), b"\x89PNG\r\n\x1a\n")
        self.assertIn("em_dash ok", out)

    def test_states_look_the_same(self):
        """After a wanted change of the look, save the sheet again and look at it:

        nbte gallery apps/enginemon/gallery.json --out docs/img/enginemon-states.png"""
        if not shutil.which("cc"):
            self.skipTest("no C compiler")
        golden = os.path.join(APP, "..", "..", "docs", "img", "enginemon-states.png")
        if not os.path.exists(golden):
            self.skipTest("the sheet is kept in the workspace only")
        sdk = os.path.dirname(os.path.realpath(os.path.join(APP, "vendor", "nbte")))
        with tempfile.TemporaryDirectory(prefix="enginemon-test-") as tmp:
            run = subprocess.run([sys.executable, "-m", "nbte.gallery", os.path.join(APP, "gallery.json"),
                                  "--check", golden, "--out", os.path.join(tmp, "rejected.png")],
                                 cwd=sdk, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


class XmlTest(unittest.TestCase):
    def test_ids_match(self):
        root = ET.parse(os.path.join(APP, "res", "EngineMon.xml")).getroot()
        ids = {int(e.get("id")) for e in root.iter() if e.get("id")}
        source = ""
        for name in ("enginemon_app.cpp", "em_logscreen.hpp"):
            with open(os.path.join(APP, "src", name), encoding="utf-8") as f:
                source += f.read()
        found = re.findall(r"const unsigned k\w+ = (\d+);", source)
        used = {int(v) for v in found if int(v) >= 17000}       # HMI ids, not timings
        self.assertTrue(used)
        self.assertEqual(used - ids, set())

    def test_main_is_map_screen(self):
        root = ET.parse(os.path.join(APP, "res", "EngineMon.xml")).getroot()
        state = [e for e in root.iter() if e.get("id") == "17025"]
        self.assertEqual([e.tag for e in state], ["mapHmiState"])      # the right-hand panel exists only there

    def test_entry_opens_list(self):
        root = ET.parse(os.path.join(APP, "res", "EngineMon.xml")).getroot()
        actions = {e.get("id"): e.get("target") for e in root.iter("hmiAction")}
        entry = next(root.iter("entryButton")).get("action")
        self.assertEqual(actions[entry], "17025")
        for state_id in ("17070", "17090"):                              # the knob's list under the window
            state = [e for e in root.iter("hmiState") if e.get("id") == state_id]
            self.assertEqual(len(list(state[0].iter("list"))), 1)

    def test_start_screen_choice(self):
        """The list comes first and its first row opens the full screen; the choice lives in /var/opt."""
        root = ET.parse(os.path.join(APP, "res", "EngineMon.xml")).getroot()
        events = {e.get("id"): e.get("target") for e in root.iter("focusEvent")}
        self.assertEqual(events["17062"], "17025")
        lists = {e.get("id"): e for e in root.iter("list")}
        self.assertEqual((events["17060"], events["17064"]), ("17070", "17090"))
        self.assertEqual(lists["17047"].get("selectAction"), "17014")
        self.assertEqual(lists["17047"].get("model"), "17031")
        self.assertEqual(lists["17085"].get("model"), lists["17095"].get("model"))      # one log table, two looks
        with open(os.path.join(APP, "src", "enginemon_app.cpp"), encoding="utf-8") as f:
            source = f.read()
        self.assertIn('"/var/opt/enginemon/start.conf"', source)
        self.assertTrue("enum { kRowFull, kRowLog, kFirstValue };" in source)      # the first row
        self.assertIn("void nbte_open_screen() { openStart(); }", source)


if __name__ == "__main__":
    unittest.main()
