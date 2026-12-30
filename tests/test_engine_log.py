"""The engine log on the host: enginemon-log against a strict stand-in of the engine unit (tests/fake_dme.py)."""
import csv
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from fake_dme import FakeDme  # noqa: E402

APP = os.path.dirname(HERE)
RCB = os.path.join(APP, "..", "rcbridge", "src")
SRC = os.path.join(APP, "src")
CC = ["cc", "-std=c11", "-D_DEFAULT_SOURCE", "-D_DARWIN_C_SOURCE", "-Wall", "-Wextra", "-Werror",
      "-I", os.path.join(APP, "vendor", "nbte", "c"), "-I", SRC, "-I", RCB]
KIT = "General engine logs"


@unittest.skipUnless(shutil.which("cc"), "no C compiler")
class EngineLog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp(prefix="engine-log-")
        cls.exe, cls.unit = os.path.join(cls.tmp, "log"), os.path.join(cls.tmp, "unit")
        lib = [os.path.join(SRC, "em_log.c"), os.path.join(SRC, "em_files.c")]
        subprocess.run([*CC, os.path.join(SRC, "log_main.c"), *lib, os.path.join(RCB, "hsfz.c"),
                        "-o", cls.exe], check=True)
        subprocess.run([*CC, os.path.join(HERE, "test_log.c"), *lib, "-o", cls.unit], check=True)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def setUp(self):
        self.d = tempfile.mkdtemp(dir=self.tmp)
        self.logs, self.proc, self.dme = os.path.join(self.d, "logs"), None, None

    def tearDown(self):
        if self.proc and self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        if self.dme:
            self.dme.close()

    def put(self, name, text):
        with open(os.path.join(self.d, name), "w") as f:
            f.write(text)

    def start(self, params="", port=None, **kw):
        self.dme = FakeDme(**kw)
        self.put("log.conf", params)
        self.put("log.run", "")
        self.proc = subprocess.Popen([self.exe, "--run", self.d, "--conf", os.path.join(self.d, "log.conf"),
                                      "--logs", self.logs, "--gateway", "127.0.0.1", "--port",
                                      str(port or self.dme.port), "--period", "50"])

    def status(self):
        try:
            with open(os.path.join(self.d, "log.status")) as f:
                return dict(line.rstrip("\n").split("=", 1) for line in f if "=" in line)
        except OSError:
            return {}

    def wait(self, ok, timeout=15):
        end = time.time() + timeout
        while time.time() < end:
            s = self.status()
            if s and ok(s):
                return s
            time.sleep(0.02)
        self.fail("timeout, status: %s" % self.status())

    def rows(self, n):
        return self.wait(lambda s: int(s.get("rows") or 0) >= n)

    def stop(self):
        os.unlink(os.path.join(self.d, "log.run"))
        self.assertEqual(self.proc.wait(5), 0)
        return self.status()

    def table(self):
        name, = [n for n in os.listdir(self.logs) if n.endswith(".csv")]
        self.assertRegex(name, r"^engine-\d{8}-\d{6}\.csv$")
        with open(os.path.join(self.logs, name)) as f:
            text = f.read()
        lines = text.splitlines()
        return text, list(csv.DictReader(line for line in lines if not line.startswith("#")))

    def test_core(self):
        out = subprocess.run([self.unit, os.path.join(self.d, "files")], check=True, capture_output=True, text=True)
        self.assertIn("em_log ok", out.stdout)

    def test_the_kit_on_a_mevd17(self):
        self.start()                                       # nothing chosen yet: the kit
        self.rows(3)
        self.put("log.mark", "7")
        self.wait(lambda s: s["marks"] == "1")
        s = self.stop()
        self.assertEqual((s["state"], s["unit"], s["refused"], s["silent"], s["unknown"]),
                         ("stopped", "MEVD17", "0", "0", "0"))
        text, rows = self.table()
        self.assertGreaterEqual(len(rows), 4)
        r = rows[0]
        self.assertAlmostEqual(float(r["Engine speed [rpm]"]), 700, delta=10)
        self.assertEqual(r["Eccentric angle, target [deg]"], "38.5")
        self.assertEqual(r["Valvetronic motor duty [%]"], "5.0")
        self.assertEqual(r["Intake valve opens [degCA]"], "-10.5")
        self.assertEqual(r["Oil temperature [C]"], "98")
        self.assertEqual(r["Battery voltage [V]"], "14.21")
        self.assertEqual(r["Monitor: overload"], "0")
        self.assertEqual(len(r), 2 + 29)
        self.assertTrue(all(v != "" for k, v in r.items() if k != "marker"), r)
        self.assertEqual([x["marker"] for x in rows if x["marker"]], ["1"])
        self.assertIn("# ecc = 22 58A2 -> 62 58 A2 01", text)
        self.assertNotIn("F190", text)

    def test_only_reads_and_only_from_the_engine_unit(self):
        self.start()
        self.rows(2)
        self.stop()
        self.assertTrue(self.dme.requests)
        for dst, req in self.dme.requests:
            self.assertEqual((dst, len(req)), (0x12, 3))
            self.assertTrue(req[0] == 0x22 or req == b"\x19\x02\x0c", req)     # values and the fault list only
            self.assertNotEqual(req, b"\x22\xf1\x90")      # never the VIN

    def test_fault_codes_at_the_start_and_the_end(self):
        self.start("ecc")
        self.rows(2)
        self.dme.faults.append("1B0B0924")                 # a new one while the log runs
        self.stop()
        text, _ = self.table()
        self.assertEqual([x for x in text.splitlines() if x.startswith("# fault")],
                         ["# faults at the start: 1", "# fault start: 1B0A08 2F",
                          "# faults at the end: 2", "# fault end: 1B0A08 2F", "# fault end: 1B0B09 24"])

    def test_refused_fault_list_does_not_stop_the_log(self):
        self.start("ecc")
        real = self.dme.answer
        self.dme.answer = lambda dst, req: b"\x7f\x19\x11" if req[0] == 0x19 else real(dst, req)
        self.rows(2)
        self.stop()
        self.assertIn("# faults at the end: refused", self.table()[0])

    def test_every_family_gives_the_same_engine(self):
        """one warm idling engine behind each kind of unit: the same numbers, or empty where the unit has none"""
        for unit, name, unknown in (("bx8", "DME_BX8", 0), ("mg1", "MG1", 0), ("msd", "MSV90/MSD87", 21),
                                    ("diesel", "DDE diesel", 22)):
            with self.subTest(unit):
                self.tearDown()
                self.setUp()
                self.start(unit=unit)
                self.rows(2)
                s = self.stop()
                self.assertEqual((s["unit"], s["unknown"], s["refused"], s["silent"]), (name, str(unknown), "0", "0"))
                _, rows = self.table()
                r = rows[0]
                self.assertAlmostEqual(float(r["Engine speed [rpm]"]), 700, delta=10)
                self.assertEqual((r["Battery voltage [V]"], r["Coolant temperature [C]"], r["Oil temperature [C]"]),
                                 ("14.21", "92", "98"))
                petrol = unit in ("bx8", "mg1")
                self.assertEqual(r["Eccentric angle, target [deg]"], "38.5" if petrol else "")
                self.assertEqual(r["Intake valve opens [degCA]"], "-10.5" if petrol else "")
                # 4510 is a spread on MSD87
                self.assertEqual(r["Monitor: steady-state deviation"], "0" if petrol else "")
                self.assertEqual(r["Intake VANOS duty [%]"], "" if unit == "diesel" else "48.0")

    def test_a_unit_outside_the_tables(self):
        self.start("ecc", unit="unknown")
        self.rows(2)
        self.stop()
        self.assertIn("the numbers may be wrong", self.table()[0])

    def test_a_refused_and_an_odd_reply_are_empty_not_zero(self):
        self.start("ecc,lift,coolant", fixed={0x58A2: b"\1", 0x4300: b"\xba"})
        self.dme.fixed[0x4602] = None
        real = self.dme.answer
        self.dme.answer = lambda dst, req: b"\x7f\x22\x31" if req == b"\x22\x46\x02" else real(dst, req)
        self.rows(2)
        s = self.stop()
        self.assertEqual((s["refused"], s["silent"]), ("1", "1"))
        _, rows = self.table()
        self.assertEqual((rows[0]["Eccentric angle [deg]"], rows[0]["Intake valve lift [mm]"]), ("", ""))
        self.assertEqual(rows[0]["Coolant temperature [C]"], "92")

    def test_a_silent_value_does_not_stop_the_log(self):
        self.start("ecc,coolant", silent=[0x58A2])
        s = self.rows(6)
        self.assertEqual(s["silent"], "1")
        self.stop()
        self.assertLessEqual([r for _, r in self.dme.requests].count(b"\x22\x58\xa2"), 4)

    def test_a_unit_without_a_table_is_refused(self):
        self.start(unit="other")
        self.assertEqual(self.proc.wait(5), 0)
        self.assertEqual(self.status()["why"], "this engine unit is not supported")
        self.assertFalse(os.path.exists(self.logs))

    def test_no_gateway_leaves_no_file(self):
        self.start(port=1)
        s = self.wait(lambda s: s["why"])
        self.assertIn("no gateway", s["why"])
        s = self.stop()
        self.assertEqual(s["why"], "stopped before the first answer")
        self.assertFalse(os.path.exists(self.logs))

    def test_the_kit_has_everything_on_the_owners_list(self):
        with open(os.path.join(SRC, "em_log.c"), encoding="utf-8") as f:
            keys = re.findall(r'\{"(\w+)", "[^"]+", "[^"]*", 1,', f.read())
        self.assertEqual(len(keys), 29)


if __name__ == "__main__":
    unittest.main()
