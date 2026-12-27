# 魅族工具箱 · 整机自检 / Device self-check

首页进入自检，默认日常模式。界面跟随系统语言，页内可切换英文和中文。检查在本机按需运行，不联网，不改服务、无线或电源设置。应用退出后重新启动默认仍为日常模式。

| 模式 | 判据 | 命令行 |
|---|---|---|
| 日常自检 / Daily check | 不读取装机清单。检查必需包在位、运行内核编号与已装内核修订的关系、模块目录归属和索引、libqmi 的两个定位接口 | `meizu20-self-check` |
| 装机验收 / Installation verification | 按随包清单严格核对版本、内核编号及 libqmi 下限。无有效清单时相关项无法判定 | `meizu20-self-check --install` |

两种模式均检查启动参数、服务、固件、音频保护启动记录和硬件注册状态。设备节点只说明已识别，未看到节点或权限不足会标为无法判定。实际通话、解锁、唤醒、四摄、GNSS、音质、振动、灯效、红外和 NFC 仍需手测。自动项全过仅指本次有对应证据的自动检查。CLI 输出 JSON，退出码 0 通过、1 有失败、2 不完整。

Nura 使用 Kirigami 入口，Marathon 使用独立 Qt Quick 入口及单独的启动标志、包名、清单。两端各自打包，不互装 APK。清单位于 `/usr/share/ringlight/self-check.json`，版本变更时同步更新。用户单元 `meizu20-self-check.service` 和 `meizu20-install-check.service` 共享执行锁，在用户运行目录中分别原子写入同名 JSON。报告只在本次开机有效，复制摘要排除原始日志、启动参数和启动标识。

Nura 图形界面的装机验收在开始时通过 polkit 一次授权，固定助手以隔离模式运行只读检查器，输出由普通用户界面保存。取消或失败不会复用之前的通过结果。日常自检默认不提权，点按受限 IIO 项时可单独授权。IIO 助手不接收参数，只比较 systemd 给出的传感器进程可执行文件和已安装文件的设备号及 inode，并复核 PID。拒绝或超时不改变判定。再次运行会重新检查，不继承授权结果。Marathon 当前没有认证代理，不安装该助手或免密规则。

运行 `python3 tests/self_check.py` 测试两种模式。Nura 开发安装用 `make install-self-check PREFIX=/usr` 配合新版 GUI、Main.qml 与对应装机清单。


网络页面仅在前台可见时刷新。每次异步读取地址、链路与路由，整体超时 3 秒，未完成时不叠加查询。Wi-Fi 设备识别检查驱动及网络接口，未关联热点不会导致失败。高通 GNSS 初始化服务指 `modem-gnss.service`，本机由 ModemManager 提供定位，通用初始化服务应保持禁用。
