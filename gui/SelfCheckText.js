// SPDX-License-Identifier: GPL-3.0-or-later
.pragma library
const english = {
    "Cirrus 固件件数":"Cirrus firmware files", "libqmi 定位接口":"libqmi location API",
    "不匹配":"Mismatch", "匹配":"Match", "不可用":"Unavailable", "可用":"Available",
    "不同文件":"Different files", "同一文件":"Same file", "传感器进程与磁盘文件":"IIO executable",
    "内核代际":"Kernel build", "启动参数":"Boot arguments", "失败单元数":"Failed units",
    "安装数据库不可读或格式异常":"Cannot read the package database", "已安装":"Installed",
    "当前用户无法核实进程文件":"Permission required to compare files",
    "扬声器与听筒配置件数":"Speaker and receiver profiles", "无有效基线":"No valid baseline",
    "高通 GNSS 初始化服务 (modem-gnss)":"Qualcomm GNSS setup (modem-gnss)", "Wi-Fi 驱动与接口":"Wi-Fi driver and interface", "未找到":"Not found",
    "未见记录或日志受限，不代表音频实测结果":"No accessible protection record. Audio still needs testing.",
    "本次启动音频保护记录":"Audio protection this boot", "查看系统失败单元":"Review failed units",
    "核对 libqmi 版本":"Check the libqmi version", "核对 modem-gnss 配置":"Check modem-gnss settings",
    "核对传感器子包":"Check sensor packages", "核对启动镜像与内核包":"Check the boot image and kernel package",
    "核对启动项":"Check the boot entry", "核对固件目录":"Check the firmware directory",
    "核对本地安装包":"Check the installed package", "核对音频配置":"Check audio profiles",
    "检查传感器服务":"Check the sensor service", "检查内核包和模块索引":"Check kernel modules and their index",
    "检查升级后进程":"Check the running service after upgrade", "检查定位接口依赖":"Check location API dependencies",
    "禁用或不存在":"Disabled or absent", "稍后复查服务状态":"Check service status again later",
    "缺包":"Missing", "缺少版本基线":"Missing baseline", "距离传感器":"Proximity sensor",
    "运行内核模块目录":"Kernel module directory", "已识别":"Detected",
    "未发现节点或访问受限":"Device not visible or access restricted", "DSI 屏幕与背光":"DSI display and backlight",
    "Adreno 图形处理器":"Adreno GPU", "UFS 存储":"UFS storage", "USB-C 控制器":"USB-C controller",
    "温度传感器":"Thermal sensors", "蓝牙":"Bluetooth", "红外发射器":"Infrared transmitter",
    "QFS4008 指纹驱动":"QFS4008 fingerprint driver", "相机采集控制器":"Camera capture controller",
    "音频播放与录音节点":"Audio playback and capture devices", "双环灯控制器":"Both ring light controllers",
    "双功放驱动":"Both amplifier drivers", "触摸屏":"Touchscreen", "电源键与侧键":"Power and side keys",
    "振动马达驱动":"Haptic motor driver", "电池与 USB 供电":"Battery and USB power",
    "硬件时钟":"Hardware clock", "Iris 视频编解码":"Iris video encoder and decoder",
    "检查协处理器状态":"Check remote processor state", "加速度计":"Accelerometer", "环境光传感器":"Ambient light sensor"
}
function translate(value, zh) {
    if (zh || !value) return value
    if (value.startsWith("未安装 ")) return "Not installed: " + value.slice(4)
    return english[value] || value
}
