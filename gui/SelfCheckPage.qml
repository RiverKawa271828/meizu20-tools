// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
	id: page
	title: qsTr("整机自检")
	readonly property var result: selfCheck ? selfCheck.report : ({})
	readonly property bool busy: selfCheck ? selfCheck.busy : false
	readonly property var rows: result.rows || []
	readonly property var labels: ({"pass":"通过", "fail":"失败", "unknown":"无法判定", "skip":"不适用"})
	property bool copied: false

	function count(status) {
		return rows.filter(row => row.status === status).length
	}

	FormCard.FormCard {
		FormCard.FormTextDelegate {
			text: page.busy ? "检查中 · 已检查 " + page.rows.length + " 项"
				: ({"pass":"自动项通过", "fail":"有项目失败", "unknown":"检查不完整",
					"error":"自检未完成"})[page.result.state] || "离线只读检查"
			description: page.result.state === "error" ? "请核对自检服务是否已安装，再重试。"
				: page.rows.length ? page.result.build + " · " + page.result.date + "\n"
					+ "通过 " + page.count("pass") + " · 失败 " + page.count("fail")
					+ " · 无法判定 " + page.count("unknown") + " · 不适用 " + page.count("skip")
				: "不联网，不修改设置。检查期间可以返回。"
		}
		FormCard.FormButtonDelegate {
			text: page.busy ? "正在检查…" : page.rows.length ? "重新检查" : "开始自检"
			icon.name: "view-refresh"
			enabled: !page.busy
			onClicked: {
				page.copied = false
				selfCheck.start()
			}
		}
		FormCard.FormButtonDelegate {
			visible: !page.busy && page.rows.length > 0
			text: page.copied ? "已复制脱敏摘要" : "复制脱敏摘要"
			icon.name: "edit-copy"
			onClicked: {
				selfCheck.copySummary()
				page.copied = true
			}
		}
	}
	FormCard.FormHeader { title: "待手测" }
	FormCard.FormCard {
		FormCard.FormTextDelegate {
			text: "通话、指纹与 PIN、亮屏与唤醒、四摄、NFC 实卡"
			description: "自动项通过后，仍需单独复验这些功能。"
		}
	}
	Repeater {
		model: ["启动与软件", "系统服务", "传感器与音频"]
		Column {
			id: group
			required property int index
			required property string modelData
			Layout.fillWidth: true
			readonly property var items: page.rows.filter(row => row.group === group.index)
			visible: items.length > 0
			FormCard.FormHeader { title: group.modelData; width: parent.width }
			FormCard.FormCard {
				width: parent.width
				Repeater {
					model: group.items
					FormCard.FormButtonDelegate {
						required property var modelData
						property bool expanded: false
						text: page.labels[modelData.status] + " · " + modelData.name
						description: expanded ? "期望 " + modelData.expected + "\n实测 " + modelData.actual
							+ (modelData.reason ? "\n" + modelData.reason : "") : modelData.reason
						onClicked: expanded = !expanded
					}
				}
			}
		}
	}
}
