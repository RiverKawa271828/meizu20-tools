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
        self.write("/proc/sys/kernel/osrelease", "7.4.0")
        self.write("/usr/lib/modules/7.4.0/modules.dep", "test.ko:")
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
        self.write("sys/devices/1c00000.pcie/phy3/index", "3")
        radio = self.root / "sys/class/ieee80211/phy3"
        radio.parent.mkdir(parents=True)
        radio.symlink_to(self.root / "sys/devices/1c00000.pcie/phy3")
        self.answers = {"iw": "WoWLAN is enabled: wake up on magic packet", "apk": "=", "ActiveState": "active", "MainPID": "42",
                        "NFailedUnits": "0", "busctl": "b true",
                        "LoadState,UnitFileState": "LoadState=loaded\nUnitFileState=disabled",
                        "journalctl": "private CSPL protection RUNNING"}

    def write(self, name, data=""):
        p = self.root / name.lstrip("/")
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(data)
        return p

    def check(self):
        self.write("/lib/apk/db/installed", "".join(f"P:{p}\nV:{v}\n" + ("F:usr/lib/modules/7.4.0\n" if p == "linux-meizu-meizu20" else "") + "\n" for p, v in self.db.items()))
        def run(*args):
            return next(self.answers[a] for a in args if a in self.answers)
        with patch.dict(m["check"].__globals__, hardware=lambda *args: None,
                        qmi_compatible=lambda d: True):
            report = m["check"](self.root, run)
        self.assertNotIn("private", json.dumps(report))
        self.rows = {r["id"]: r["status"] for r in report["rows"]}
        self.assertEqual(len(self.rows), len(report["rows"]))
        return report

    def test_wowlan_readback(self):
        self.answers["iw"] = "WoWLAN is disabled."
        self.check()
        self.assertEqual(self.rows["service.meizu-wowlan"], "fail")
        self.answers["iw"] = None
        self.check()
        self.assertEqual(self.rows["service.meizu-wowlan"], "unknown")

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
        for p in ("libcamera", "boot", "failed"):
            self.assertEqual(self.rows[p], "fail")

    def test_unpinned(self):
        self.db["meizu20-tools"] = "9.0-r999"
        self.db["libcamera"] = "2.0-r1"
        self.assertEqual(self.check()["state"], "pass")

    def test_incomplete(self):
        self.answers.update(journalctl=None, ActiveState="activating", NFailedUnits="")
        self.answers["LoadState,UnitFileState"] = ""
        del self.db["gst-plugins-good"]
        self.assertEqual(self.check()["state"], "unknown")
        self.assertEqual(self.rows["gst-iris-meizu20"], "skip")
        for p in ("cspl", "legacy", "failed", "service.ModemManager"):
            self.assertEqual(self.rows[p], "unknown")

    def test_daily(self):
        self.write("/proc/sys/kernel/osrelease", "7.4.0")
        index = self.write("/usr/lib/modules/7.4.0/modules.dep", "test.ko:")
        self.db["meizu20-tools"] = "2.0-r99"
        self.assertEqual(self.check()["state"], "pass")
        self.db["linux-meizu-meizu20"] = "7.4-r8"
        self.write("/proc/sys/kernel/version", "#9 SMP")
        self.assertEqual(self.check()["state"], "pass")
        index.unlink()
        self.assertEqual(self.check()["state"], "fail")
        self.assertEqual(self.rows["modules"], "fail")
        self.write("/proc/sys/kernel/version", "#3 SMP")
        del self.db["libcamera"]
        self.check()
        self.assertEqual(self.rows["kernel"], "fail")
        self.assertEqual(self.rows["libcamera"], "fail")

    def test_marathon(self):
        self.write("/usr/share/ringlight/self-check-marathon")
        self.write("/proc/cmdline", "marathon.boot=1")
        self.db = dict.fromkeys(m["MARATHON_PACKAGES"], "1-r2")
        self.db.update(dict.fromkeys(["libqmi", "iio-sensor-proxy-meizu20-systemd",
                                     "iio-sensor-proxy-meizu20-udev"], "1-r1"))
        self.assertEqual(self.check()["state"], "pass")
        self.assertNotIn("neardevil", self.rows)
        self.assertNotIn("callaudiod", self.rows)
        self.write("/proc/cmdline", "nura.boot=1")
        self.assertEqual(self.check()["state"], "fail")

    def test_hardware(self):
        self.write("/sys/class/input/event4/device/name", "aw8697-haptics")
        self.write("/sys/class/remoteproc/remoteproc0/name", "modem")
        self.write("/sys/class/remoteproc/remoteproc0/state", "crashed")
        rows = {}
        m["hardware"](lambda p: self.root / p.lstrip("/"), lambda *a: None,
                      lambda key, name, want, got, *args: rows.update({key: got}))
        self.assertEqual(len(rows), 25)
        self.assertEqual(rows["hw.modem"], "crashed")
        self.assertEqual(rows["hw.haptics"], "已识别")
        self.assertIsNone(rows["hw.wifi"])

    def test_wifi_requires_driver_and_interface(self):
        def wifi():
            rows = {}
            m["hardware"](lambda p: self.root / p.lstrip("/"), lambda *a: None,
                          lambda key, name, want, got, *args: rows.update({key: got}))
            return rows["hw.wifi"]
        self.write("/sys/class/ieee80211/phy1/device/driver")
        self.assertIsNone(wifi())
        self.write("/sys/class/ieee80211/phy1/device/net/wlan0")
        self.assertEqual(wifi(), "已识别")

    def test_timeout(self):
        with patch("subprocess.run", side_effect=subprocess.TimeoutExpired("cmd", 2)):
            self.assertIsNone(m["command"]("cmd"))

    def test_corrupt(self):
        self.db.clear()
        self.assertEqual(self.check()["state"], "unknown")
        self.assertEqual(self.rows["libcamera"], "unknown")


if __name__ == "__main__":
    unittest.main()
