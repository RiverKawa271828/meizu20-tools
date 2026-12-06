# meizu20-tools

Device-specific userspace tooling for the Meizu 20 (m2381, SM8550) running
postmarketOS / mainline Linux. Independent source repository — the packaging
recipe (APKBUILD) lives in the [pmaports fork](https://github.com/RiverKawa271828/pmaports)
under `device/downstream/meizu20-tools/`, which pins a tarball of this repo
from GitHub Releases.

**License:** GPL-3.0-or-later (see `LICENSE`).
**Porting campaign / hard-won context:** [nura-meizu-m2381](https://github.com/RiverKawa271828/nura-meizu-m2381).

## Contents

| Path | What |
|---|---|
| `src/` | Modular C LED-ring engine (`ringlight`): one effect = `src/eff_<name>.c` + one line in `src/effects.c`. Dual SY7808 ring flash, 6 lamps, per-lamp on/off + current control. |
| `gui/` | `ringlight-gui` (Qt6/Kirigami toolbox): light show, GNSS/compass page (GPS switch via ModemManager `Location.Setup`, NMEA position with WGS-84/GCJ-02, tilt-compensated compass + bubble levels via libssc), network page. `gui/svqmi.c` = plain-C raw AF_QIPCRTR QMI LOC side-channel feeding the per-constellation (BeiDou/GLONASS/Galileo/GPS) satellite row — libqmi's typed API can't express the 48-bit stock event mask that opens the SV-info gate, so we speak QRTR/QMI by hand; `gui/svqmi-test.c` = headless protocol harness for it (not packaged). |
| `prox-guard.c` | Pocket guard: claims the proximity sensor (iio-sensor-proxy / SSC), blanks the panel with `kscreen-doctor --dpms off` while near. systemd user unit + preset. |
| `ringlight-sensor.c` | Shake trigger daemon (libssc accel → restart the live-show unit). |
| `led-helper` | Root helper (pkexec + one polkit action) to arm/kill boot LED effects. |
| `scripts/` | On-device research/demos driving the LEDs over I²C (`flow.sh`, `breath.sh`, `chase.sh`) — experimental, not packaged. |
| `docs/led-ring-guide.md` | Full 6-lamp ring bring-up guide (hardware map, register atlas, calibrations). |
| `*.service`, `*.preset`, `*.rules`, `*.policy`, `*.desktop`, `*.trigger` | systemd units/presets, polkit surface, udev-ish rules, desktop entry, apk trigger. |

## Building

The C engine builds anywhere:

```
make            # ringlight (dependency-free)
```

The GUI needs Qt6 Quick/Qml, glib, libssc (+ moc from qt6-qtbase-dev); the
full package build (all four binaries + install layout) is the APKBUILD's
job — see the pmaports fork.

## Releases

Every source change ships as a git tag `v<pkgver>-r<pkgrel>` with a
deterministic `git archive` tarball attached to the matching GitHub Release;
the pmaports APKBUILD pins that asset by URL. Use `script/release.sh` for
the whole ceremony (commit → tag → push → release asset → APKBUILD bump →
checksum → optional build).

## 简述（中文）

魅族 20（m2381）专属用户态工具集：环形闪光灯（双 SY7808、六灯独立控制）C
引擎与灯效、Kirigami 工具箱 GUI（灯效秀 / GNSS·罗盘 / 网络）、口袋守护
prox-guard、摇动触发、root 助手与 systemd 单元。打包配方在 pmaports fork；
发布 = git tag + Release tarball，APKBUILD 按 URL 钉死。移植战役叙事与
方法论见 nura-meizu-m2381 仓。
