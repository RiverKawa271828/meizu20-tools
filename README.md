# meizu20-tools

Device-specific userspace tooling for the Meizu 20 (m2381, SM8550) running
postmarketOS / mainline Linux. Independent source repository — the packaging
recipe (APKBUILD) lives in the [pmaports fork](https://github.com/RiverKawa271828/pmaports)
under `device/downstream/meizu20-tools/`, which pins a tarball of this repo
from GitHub Releases.

**License:** GPL-3.0-or-later (see `LICENSE`).
**Porting campaign / hard-won context:** [nura-meizu-m2381](https://github.com/RiverKawa271828/nura-meizu-m2381).

## Contents

Planned for Plasma Mobile — [整机自检 · scope and acceptance criteria](docs/self-check.md).

| Path | What |
|---|---|
| `src/` | Modular C LED-ring engine (`ringlight`): one effect = `src/eff_<name>.c` + one line in `src/effects.c`. Dual SY7808 ring flash, 6 lamps, per-lamp on/off + current control. |
| `gui/` | `ringlight-gui` (Qt6 toolbox): shared C++/D-Bus/libssc backend (`main.cpp`) with two QML frontends — Kirigami FormCard (`gui/*.qml`) for Plasma Mobile / Nura, and standalone pure QtQuick Controls (`gui/marathon/*.qml`, zero KF6 deps) for Marathon OS. Covers light show, GNSS/compass (GPS switch via ModemManager `Location.Setup`, NMEA position with WGS-84/GCJ-02, tilt-compensated compass + bubble levels via libssc), and network status. The Kirigami NFC page loads an optional switch via NearDevil (org.kde.plasma.private.nfc). It follows the Plasma session setting and leaves NFC unchanged when the toolbox closes. Used satellite counts come from the same position report as the fix. Nura ModemManager r6 emits `$PNURA,UTC,GPS,GLONASS,BeiDou,Galileo,QZSS,SBAS,NavIC,other*HH`. The toolbox requires matching GGA time and total, and shows a dash when the breakdown is unavailable. The standalone `svqmi-test` harness is for protocol diagnostics only. |
| `ringlight-sensor.c` | Shake trigger daemon (libssc accel → restart the live-show unit). |
| `led-helper` | Root helper (pkexec + one polkit action) to arm/kill boot LED effects. |
| `scripts/` | On-device research/demos driving the LEDs over I²C (`flow.sh`, `breath.sh`, `chase.sh`) — experimental, not packaged. |
| `docs/led-ring-guide.md` | Full 6-lamp ring bring-up guide (hardware map, register atlas, calibrations). |
| `*.service`, `*.preset`, `*.rules`, `*.policy`, `*.desktop`, `*.svg`, `*.trigger` | systemd units/presets, Plasma (`50-ringlight.rules`) and Marathon (`50-ringlight-marathon.rules`) polkit rules, desktop entry + icon, apk trigger. |

## Building

The C engine builds anywhere:

```
make            # ringlight (dependency-free)
```

The GUI needs Linux UAPI headers, Qt6 Quick/Qml/DBus, glib, libssc (+ moc from qt6-qtbase-dev); the
full package build (three binaries + install layout) is the APKBUILD's
job — see the pmaports fork (Plasma/Nura) and Marathon-Shell `packaging/packages/meizu20-tools/` (Marathon OS).

## Infrared on Plasma Mobile

Open **Infrared** and press **Send infrared** to try SOS. Edit the message
using letters and digits, or enter Morse directly (`... --- ...`). In raw
Morse, spaces separate letters and a slash separates words. Preview and
transmission use the same encoding. Stop, leave the page or switch apps to
cancel. There is no automatic repeat.

The onboard LIRC transmitter needs the meizu-ir driver and the device
package's active-seat rule for `/dev/meizu-ir`. A dot lasts 100 ms and a
dash 300 ms. Each uses 4 ms bursts at 38 kHz every 20 ms. Gaps within a
letter, between letters and between words are 1, 3 and 7 dots. Completion
indicates that writes succeeded. Use an IR-sensitive camera to check light
output. Run `c++ tests/morse.cpp -o /tmp/test-morse && /tmp/test-morse` for
the encoder tests.

## NFC on Plasma Mobile

Open NFC before tapping a card. The page listens for Linux NFC target events
on nfc0 and reads matching org.neard.Record objects. It displays the last
identified card, including its UID when available. A cached target can be
shown when opening the page with an active reader. It does not prove the
card is still present. Leaving the page drops the in-memory result.
Only an explicit Copy UID action sends the identifier to the clipboard.

Text, links, smart posters and text vCards are displayed as plain text.
A missing NDEF record does not imply an empty card. The toolbox never
authenticates to Classic sectors or writes to a card. If polling stops,
remove the card and toggle NFC off and on before the next tap.

## Releases

Every source change ships as a git tag `v<pkgver>-r<pkgrel>` with a
deterministic `git archive` tarball attached to the matching GitHub Release;
both APKBUILDs pin that asset by URL. Use `script/release.sh` for
the whole ceremony (commit → tag → push → release asset → APKBUILD bump →
checksum → optional build).

## 简述（中文）

魅族 20（m2381）专属用户态工具集，同时适配 Nura/Plasma Mobile（Kirigami 前端）与
Marathon OS（纯 QtQuick 零 KF6 依赖前端）：环形闪光灯（双 SY7808、六灯独立控制）C
引擎与灯效、工具箱 GUI（灯效秀 / GNSS·罗盘 / 网络）、摇动触发、root 助手与
systemd 单元。打包配方分别在 pmaports fork（Plasma）与 Marathon-Shell 仓（Marathon）；
发布 = git tag + Release tarball，APKBUILD 按 URL 钉死。移植战役叙事与
方法论见 nura-meizu-m2381 仓。
