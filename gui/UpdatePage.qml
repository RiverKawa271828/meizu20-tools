// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Dialogs
import org.kde.kirigami as Kirigami

Kirigami.ScrollablePage {
    id: page
    title: "Nura 系统升级"
    property url selected
    property string pending: ""
    function confirmAction(verb, warning) {
        pending = verb
        confirm.text = warning
        confirm.open()
    }

    Dialogs.FolderDialog {
        id: chooser
        title: "选择含三个 ZIP 的本地目录"
        onAccepted: {
            page.selected = selectedFolder
            nuraUpdate.run("check", page.selected)
        }
    }
    Dialogs.MessageDialog {
        id: confirm
        title: "确认更新操作"
        buttons: Dialogs.MessageDialog.Ok | Dialogs.MessageDialog.Cancel
        onAccepted: nuraUpdate.run(page.pending, page.selected)
    }
    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "先备份，接通电源并充至 60% 以上，至少留出 12 GiB。将同一轮的 Mu、ESP 和当前桌面的根镜像三个 ZIP 放在一个目录内。请从可信来源核对 SHA-256，检查不会自动安装。"
        }
        Controls.Button {
            Layout.fillWidth: true
            enabled: !!nuraUpdate && !nuraUpdate.busy
            text: "选择目录并检查"
            onClicked: chooser.open()
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: page.selected.toString().length > 0
            text: page.selected.toString()
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
        }
        Controls.ProgressBar {
            Layout.fillWidth: true
            visible: !!nuraUpdate && nuraUpdate.busy
            indeterminate: true
        }
        Controls.Label {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            text: nuraUpdate ? nuraUpdate.output : ""
        }
        Controls.Button {
            Layout.fillWidth: true
            visible: !!nuraUpdate && nuraUpdate.offer !== "" && page.selected.toString() !== ""
            text: "准备系统并更新启动菜单"
            onClicked: page.confirmAction(nuraUpdate.offer,
                "请先核对来源、备份和救援手段。将写入 recovery_a 并改变默认启动项，断电可能导致无法启动。共享配置与个人数据不会随系统回退。继续？")
        }
        Controls.Button {
            Layout.fillWidth: true
            enabled: !!nuraUpdate && !nuraUpdate.busy
            text: "查询更新状态"
            onClicked: nuraUpdate.run("status", page.selected)
        }
        Controls.Label {
            Layout.fillWidth: true
            text: "恢复与清理"
            font.bold: true
        }
        Controls.ComboBox {
            id: recovery
            Layout.fillWidth: true
            enabled: !!nuraUpdate && !nuraUpdate.busy
            model: ["恢复上一版启动菜单", "继续写入已暂存的启动菜单", "清除已撤回的系统目录", "清理中断文件", "清除预检缓存"]
        }
        Controls.Button {
            Layout.fillWidth: true
            enabled: !!nuraUpdate && !nuraUpdate.busy
            text: "执行所选操作"
            onClicked: page.confirmAction(["trial-revert", "kernel-resume", "trial-discard", "discard-incomplete", "clear-cache"][recovery.currentIndex],
                recovery.currentText + "？请先查询状态。涉及启动菜单时将写入 recovery_a，请保持接电。")
        }
    }
}
