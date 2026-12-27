# SPDX-License-Identifier: GPL-3.0-or-later
import json
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import patch
import subprocess

m = runpy.run_path(str(Path(__file__).resolve().parents[1] / "meizu20-self-check"))


class Checks(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.versions = dict.fromkeys(m["PACKAGES"], "1-r2")
        self.base = self.write(m["BASE"], json.dumps(dict(schema=1, build="test",
            target="meizu-meizu20/plasma-mobile", packages=self.versions)))
        self.db = dict(self.versions, libqmi="1.38.0_git20261115-r0")
        self.db.update(dict.fromkeys(["iio-sensor-proxy-systemd", "iio-sensor-proxy-udev",
                                     "plasma-mobile", "gst-plugins-good"], "1-r1"))
        self.write("/proc/cmdline", "secret=private nura.boot=1")
        self.write("/proc/sys/kernel/version", "#3 SMP")
        self.write("/proc/sys/kernel/random/boot_id", "test")
        exe = self.write("/proc/42/exe")
        target = self.root / "usr/libexec/iio-sensor-proxy"
        target.parent.mkdir(parents=True)
        target.hardlink_to(exe)
        for i in range(6):
            self.write("/lib/firmware/cirrus/" + str(i))
        for name in ("spk", "rcv"):
            self.write("/lib/firmware/" + name + "-music.txt")
        self.answers = {"apk": "=", "ActiveState": "active", "MainPID": "42",
                        "NFailedUnits": "0", "busctl": "b true",
                        "LoadState,UnitFileState": "LoadState=loaded\nUnitFileState=disabled",
                        "journalctl": "private CSPL protection RUNNING"}

    def write(self, name, data=""):
        p = self.root / name.lstrip("/")
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(data)
        return p

    def check(self):
        self.write("/lib/apk/db/installed", "".join(f"P:{p}\nV:{v}\n\n" for p, v in self.db.items()))
        def run(*args):
            return next(self.answers[a] for a in args if a in self.answers)
        report = m["check"](self.root, run)
        self.assertNotIn("private", json.dumps(report))
        self.rows = {r["id"]: r["status"] for r in report["rows"]}
        self.assertEqual(len(self.rows), len(report["rows"]))
        return report

    def test_good(self):
        report = self.check()
        self.assertEqual(report["state"], "pass")
        f = self.root / "report"
        m["save"](f, report)
        self.assertEqual(f.stat().st_mode & 0o777, 0o600)
        self.assertEqual(json.loads(f.read_text()), report)

    def test_regression(self):
        self.db["meizu20-tools"] = "1-r1"
        del self.db["libcamera"]
        self.write("/proc/cmdline", "nura.boot=10")
        self.answers["NFailedUnits"] = "1"
        self.assertEqual(self.check()["state"], "fail")
        for p in ("meizu20-tools", "libcamera", "boot", "failed"):
            self.assertEqual(self.rows[p], "fail")

    def test_no_baseline(self):
        self.base.unlink()
        self.assertEqual(self.check()["state"], "unknown")
        self.assertEqual(self.rows["boot"], "pass")
        self.assertEqual(self.rows["kernel"], "unknown")

    def test_incomplete(self):
        self.answers.update(journalctl=None, ActiveState="activating", NFailedUnits="")
        self.answers["LoadState,UnitFileState"] = ""
        del self.db["gst-plugins-good"]
        self.assertEqual(self.check()["state"], "unknown")
        self.assertEqual(self.rows["gst-iris-meizu20"], "skip")
        for p in ("cspl", "legacy", "failed", "service.ModemManager"):
            self.assertEqual(self.rows[p], "unknown")

    def test_timeout(self):
        with patch("subprocess.run", side_effect=subprocess.TimeoutExpired("cmd", 2)):
            self.assertIsNone(m["command"]("cmd"))

    def test_corrupt(self):
        self.db.clear()
        self.assertEqual(self.check()["state"], "unknown")
        self.assertEqual(self.rows["libcamera"], "unknown")


if __name__ == "__main__":
    unittest.main()
