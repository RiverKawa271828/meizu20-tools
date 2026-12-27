// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "SelfCheckText.js" as Words

Flickable {
    id: page
    property bool zh: Qt.locale().name.startsWith("zh")
    property bool copied: false
    readonly property string pageTitle: tr2("整机自检", "Device self-check")
    readonly property bool ready: selfCheck && typeof selfCheck.selectMode === "function"
    readonly property bool busy: ready && selfCheck.busy
    readonly property bool strict: ready && selfCheck.strict
    readonly property var result: ready ? selfCheck.report : ({})
    readonly property var rows: result.rows || []
    readonly property var labels: zh ? ({"pass":"通过","fail":"失败","unknown":"无法判定","skip":"不适用"})
                                     : ({"pass":"Pass","fail":"Fail","unknown":"Unknown","skip":"N/A"})
    readonly property string mode: strict ? tr2("装机验收", "Installation verification") : tr2("日常自检", "Daily check")
    readonly property string current: strict ? word(result.build) || "" : mode
    readonly property bool marathon: page.StackView.view !== null
    readonly property color ink: marathon ? "#f2f4f8" : palette.text
    readonly property color faint: Qt.alpha(ink, 0.72)
    readonly property color accent: marathon ? "#38bdf8" : palette.highlight
    contentWidth: width
    contentHeight: column.implicitHeight + 28
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: ScrollBar {}
    function tr2(c, e) { return zh ? c : e }
    function word(value) { return Words.translate(value, zh) }
    function count(status) { return rows.filter(row => row.status === status).length }
    function summary() {
        let lines = [mode + (strict ? " · " + current : "") + " · " + result.date]
        for (let row of rows)
            lines.push(labels[row.status] + " · " + word(row.name) + " · " + word(row.actual)
                       + " / " + word(row.expected))
        return lines.join("\n")
    }
    Component.onCompleted: if (ready && !busy) selfCheck.selectMode(false)

    component Line: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: page.ink
        font.pixelSize: 15
    }
    component ActionButton: Button {
        id: action
        Layout.fillWidth: true
        implicitHeight: Math.max(46, contentItem.implicitHeight + 20)
        opacity: enabled ? 1 : 0.55
        background: Rectangle {
            radius: 10
            color: Qt.alpha(page.accent, action.down || action.highlighted ? 0.23 : 0.09)
            border.width: action.activeFocus ? 1 : 0
            border.color: page.accent
        }
        contentItem: Text {
            text: action.text
            font.pixelSize: 15
            font.bold: action.highlighted
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: page.ink
        }
    }
    ColumnLayout {
        id: column
        x: 16
        y: 12
        width: page.width - 32
        spacing: 10
        RowLayout {
            Line { text: page.mode; font.bold: true; font.pixelSize: 19 }
            ActionButton {
                Layout.fillWidth: false
                Layout.preferredWidth: 88
                text: page.zh ? "English" : "中文"
                onClicked: { page.zh = !page.zh; page.copied = false }
            }
        }
        Line {
            color: page.faint
            text: !page.ready ? page.tr2("请重新打开工具箱以加载新版。", "Reopen the toolbox to load the update.")
                : page.strict && selfCheck.canVerify ? page.tr2("开始时统一授权，核对装机清单和受限文件。", "Authorize once at the start to check the installation baseline and protected files.")
                : page.strict ? page.tr2("严格比对随包提供的装机清单。", "Compare exact package versions against the installation baseline.")
                : page.tr2("检查当前系统、依赖和硬件，不限定软件包版本。", "Check compatibility, services and hardware without pinning package versions.")
        }
        ActionButton {
            enabled: page.ready && !page.busy
            text: page.strict ? page.tr2("切换到日常自检", "Switch to daily check")
                              : page.tr2("切换到装机验收", "Switch to installation verification")
            onClicked: { page.copied = false; selfCheck.selectMode(!page.strict) }
        }
        ActionButton {
            enabled: page.ready && !page.busy
            highlighted: true
            text: page.busy ? (selfCheck.authorizing ? page.tr2("等待授权…", "Waiting for authorization…")
                : page.tr2("检查中 · ", "Checking · ") + page.rows.length)
                : page.strict && page.ready && selfCheck.canVerify ? page.tr2("授权并验收", "Authorize and verify")
                : page.rows.length ? page.tr2("重新检查", "Run again") : page.tr2("开始自检", "Start check")
            onClicked: { page.copied = false; selfCheck.start() }
        }
        Line {
            visible: page.strict && page.ready && selfCheck.authorizationFailed && !page.busy
            text: page.tr2("验收未完成。授权已取消或检查失败，请重试。", "Verification incomplete. Authorization was cancelled or the check failed. Try again.")
        }
        Line {
            visible: !page.busy && (page.rows.length > 0 || page.result.state === "error")
            font.bold: true
            text: ({"pass":page.tr2("自动项通过", "Automated checks passed"),
                    "fail":page.tr2("有项目失败", "Some checks failed"),
                    "unknown":page.tr2("检查不完整", "Checks incomplete"),
                    "error":page.tr2("自检未完成，请重试", "Check interrupted. Retry.")})[page.result.state] || ""
        }
        Line {
            visible: page.rows.length > 0
            text: page.current + " · " + (page.result.date || "") + "\n"
                + ["pass","fail","unknown","skip"].map(k => page.labels[k] + " " + page.count(k)).join("  ·  ")
        }
        ActionButton {
            visible: !page.busy && page.rows.length > 0
            text: page.copied ? page.tr2("已复制", "Copied") : page.tr2("复制脱敏摘要", "Copy redacted summary")
            onClicked: { selfCheck.copySummary(page.summary()); page.copied = true }
        }
        Line {
            color: page.faint
            text: page.tr2("硬件识别只确认节点或服务。通话、解锁、挂睡唤醒、四摄、定位、音质、振动、灯效、红外和 NFC 实卡仍需手测。",
                "Detection confirms devices or services only. Test calls, unlock, wake, all four cameras, GNSS, audio, haptics, lights, IR and NFC cards manually.")
        }
        Repeater {
            model: page.zh ? ["启动与软件", "系统服务", "传感器与音频", "硬件识别"] :
                             ["Boot and packages", "System services", "Sensors and audio", "Hardware detection"]
            ColumnLayout {
                id: group
                required property int index
                required property string modelData
                readonly property var items: page.rows.filter(row => row.group === group.index)
                Layout.fillWidth: true
                visible: items.length > 0
                spacing: 2
                Line { text: group.modelData; font.bold: true; topPadding: 12; bottomPadding: 6 }
                Repeater {
                    model: group.items
                    ItemDelegate {
                        id: entry
                        required property var modelData
                        property bool expanded: false
                        readonly property bool restricted: modelData.id === "exe" && modelData.status === "unknown"
                        readonly property bool canVerify: restricted && !page.strict && page.ready && selfCheck.canVerify
                        Layout.fillWidth: true
                        enabled: !page.busy
                        text: page.labels[modelData.status] + " · " + page.word(modelData.name)
                        background: Rectangle {
                            radius: 6
                            color: Qt.alpha(page.ink, entry.down ? 0.14 : 0.05)
                        }
                        contentItem: ColumnLayout {
                            Line { text: entry.text; font.bold: entry.modelData.status === "fail" }
                            Line {
                                color: page.faint
                                visible: text.length > 0
                                text: entry.canVerify ? (selfCheck.authorizationFailed
                                    ? page.tr2("未完成授权核验，点按重试", "Verification incomplete. Tap to retry.")
                                    : page.tr2("点按授权，仅核对 IIO 程序文件", "Tap to authorize an IIO file comparison only"))
                                    : entry.expanded ? page.tr2("期望 ", "Expected: ") + page.word(entry.modelData.expected)
                                        + "\n" + page.tr2("实测 ", "Actual: ") + page.word(entry.modelData.actual)
                                    : page.word(entry.modelData.reason)
                            }
                        }
                        onClicked: {
                            if (canVerify) { page.copied = false; selfCheck.verifyIio() }
                            else expanded = !expanded
                        }
                    }
                }
            }
        }
    }
}
