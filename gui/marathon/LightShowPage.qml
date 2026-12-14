// SPDX-License-Identifier: GPL-3.0-or-later
// LightShowPage.qml — LED ring controls for Marathon OS.
// Row tap = 10 s preview (password-free). Trailing toggle = arm/disarm boot
// show + shake target, guarded by an explicit in-app confirmation dialog
// (Marathon ships no polkit auth agent, so polkit authorizes `user` via
// 50-ringlight-marathon.rules while this dialog preserves accidental-tap
// protection).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

Flickable {
	id: page

	readonly property string pageTitle: qsTr("Light Show")
	contentWidth: width
	contentHeight: col.implicitHeight + Style.margin * 2
	clip: true

	property string previewLabel: ""
	property string pendingKey: ""
	property string pendingName: ""
	property bool pendingEnable: false

	readonly property var modes: [
		{ key: "chase",     name: qsTr("Chase"),     desc: qsTr("Symmetric pair, clockwise") },
		{ key: "flow",      name: qsTr("Flow"),      desc: qsTr("Comet with a dark gap") },
		{ key: "breath",    name: qsTr("Breath"),    desc: qsTr("Stepped sine, dark hold") },
		{ key: "alternate", name: qsTr("Alternate"), desc: qsTr("1/3/5 ↔ 2/4/6 blink") },
		{ key: "breath2",   name: qsTr("Breath2"),   desc: qsTr("1/3/5 vs 2/4/6 anti-phase breath") },
		{ key: "random",    name: qsTr("Random"),    desc: qsTr("Router-style random blinks") },
		{ key: "dice",      name: qsTr("Dice"),      desc: qsTr("Throw: lit lamps = value, 1-6") }
	]

	Timer {
		id: previewClearTimer
		interval: 10000
		onTriggered: page.previewLabel = ""
	}

	Dialog {
		id: confirmDialog
		parent: Overlay.overlay
		anchors.centerIn: parent
		width: Math.min((parent ? parent.width : 360) - 32, 340)
		modal: true
		dim: true
		padding: 18

		background: Rectangle {
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border
		}

		contentItem: ColumnLayout {
			spacing: 12

			Text {
				Layout.fillWidth: true
				text: page.pendingEnable
					? qsTr("Arm %1?").arg(page.pendingName)
					: qsTr("Turn off LED mode?")
				color: Style.textPrimary
				font.pixelSize: 17
				font.bold: true
				wrapMode: Text.Wrap
			}

			Text {
				Layout.fillWidth: true
				text: page.pendingEnable
					? qsTr("Enables the boot LED animation and sets %1 as the shake-to-play target.").arg(page.pendingName)
					: qsTr("Disables the boot LED animation, stops any running light show, and silences shake triggers.")
				color: Style.textSecondary
				font.pixelSize: Style.fontBody
				wrapMode: Text.Wrap
			}

			RowLayout {
				Layout.fillWidth: true
				Layout.topMargin: 6
				spacing: 10

				Button {
					id: cancelBtn
					Layout.fillWidth: true
					implicitHeight: 44
					text: qsTr("Cancel")
					onClicked: confirmDialog.close()
					background: Rectangle {
						radius: 10
						color: cancelBtn.down ? Style.cardPressed : Style.surfaceAlt
						border.width: 1
						border.color: Style.border
					}
					contentItem: Text {
						text: cancelBtn.text
						color: Style.textPrimary
						font.pixelSize: 15
						font.bold: true
						horizontalAlignment: Text.AlignHCenter
						verticalAlignment: Text.AlignVCenter
					}
				}

				Button {
					id: confirmBtn
					Layout.fillWidth: true
					implicitHeight: 44
					text: page.pendingEnable ? qsTr("Arm") : qsTr("Turn off")
					onClicked: {
						confirmDialog.close();
						if (page.pendingEnable)
							ringctl.select(page.pendingKey);
						else
							ringctl.lightsOff();
					}
					background: Rectangle {
						radius: 10
						color: page.pendingEnable
							? (confirmBtn.down ? "#0284c7" : Style.accent)
							: (confirmBtn.down ? "#b91c1c" : Style.error)
					}
					contentItem: Text {
						text: confirmBtn.text
						color: page.pendingEnable ? "#06131c" : "#ffffff"
						font.pixelSize: 15
						font.bold: true
						horizontalAlignment: Text.AlignHCenter
						verticalAlignment: Text.AlignVCenter
					}
				}
			}
		}
	}

	ColumnLayout {
		id: col
		anchors {
			top: parent.top
			left: parent.left
			right: parent.right
			margins: Style.margin
		}
		spacing: Style.gap

		Rectangle {
			Layout.fillWidth: true
			implicitHeight: statusText.implicitHeight + 22
			radius: Style.radius
			color: ringctl.bootMode === "off" ? Style.infoBg : Style.positiveBg
			border.width: 1
			border.color: ringctl.bootMode === "off" ? Style.accentDim : "#166534"

			Text {
				id: statusText
				anchors {
					left: parent.left
					right: parent.right
					verticalCenter: parent.verticalCenter
					margins: 14
				}
				text: page.previewLabel !== ""
					? qsTr("Previewing: %1 (10 s)").arg(page.previewLabel)
					: ringctl.bootMode === "off"
						? qsTr("No mode armed — tap any row to preview 10 s")
						: qsTr("Armed: %1 — boot show + shake target").arg(ringctl.bootMode)
				color: Style.textPrimary
				font.pixelSize: Style.fontBody
				wrapMode: Text.Wrap
			}
		}

		Rectangle {
			visible: ringctl.statusError !== ""
			Layout.fillWidth: true
			implicitHeight: errText.implicitHeight + 22
			radius: Style.radius
			color: Style.errorBg
			border.width: 1
			border.color: Style.error

			Text {
				id: errText
				anchors {
					left: parent.left
					right: parent.right
					verticalCenter: parent.verticalCenter
					margins: 14
				}
				text: ringctl.statusError
				color: Style.textPrimary
				font.pixelSize: Style.fontBody
				wrapMode: Text.Wrap
			}
		}

		Text {
			Layout.fillWidth: true
			Layout.leftMargin: 4
			Layout.topMargin: 2
			text: qsTr("MODES")
			color: Style.textSecondary
			font.pixelSize: Style.fontSection
			font.bold: true
			font.letterSpacing: 1
		}

		Rectangle {
			Layout.fillWidth: true
			implicitHeight: modeCol.implicitHeight
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border
			clip: true

			ColumnLayout {
				id: modeCol
				anchors.left: parent.left
				anchors.right: parent.right
				spacing: 0

				Repeater {
					model: page.modes

					Item {
						id: row
						required property int index
						required property var modelData

						Layout.fillWidth: true
						implicitHeight: Math.max(Style.rowMinHeight, rowContent.implicitHeight + 22)

						Rectangle {
							anchors.fill: parent
							color: tapArea.pressed ? Style.cardPressed : "transparent"
						}

						MouseArea {
							id: tapArea
							anchors.fill: parent
							onClicked: {
								page.previewLabel = row.modelData.name;
								previewClearTimer.restart();
								ringctl.preview(row.modelData.key);
							}
						}

						RowLayout {
							id: rowContent
							anchors {
								left: parent.left
								right: parent.right
								verticalCenter: parent.verticalCenter
								leftMargin: 14
								rightMargin: 10
							}
							spacing: 10

							ColumnLayout {
								Layout.fillWidth: true
								spacing: 2

								Text {
									Layout.fillWidth: true
									text: row.modelData.name
									color: Style.textPrimary
									font.pixelSize: Style.fontTitle
									font.bold: true
									elide: Text.ElideRight
								}
								Text {
									Layout.fillWidth: true
									text: row.modelData.desc
									color: Style.textSecondary
									font.pixelSize: Style.fontBody
									wrapMode: Text.Wrap
								}
							}

							TogglePill {
								checked: ringctl.bootMode === row.modelData.key
								enabled: !ringctl.busy
								onToggled: function(nextChecked) {
									page.pendingKey = row.modelData.key;
									page.pendingName = row.modelData.name;
									page.pendingEnable = nextChecked;
									confirmDialog.open();
								}
							}
						}

						Rectangle {
							visible: row.index < page.modes.length - 1
							anchors.left: parent.left
							anchors.right: parent.right
							anchors.leftMargin: 14
							anchors.bottom: parent.bottom
							height: 1
							color: Style.divider
						}
					}
				}
			}
		}

		Text {
			Layout.fillWidth: true
			Layout.leftMargin: 4
			Layout.topMargin: 2
			text: qsTr("MOTION")
			color: Style.textSecondary
			font.pixelSize: Style.fontSection
			font.bold: true
			font.letterSpacing: 1
		}

		Rectangle {
			Layout.fillWidth: true
			implicitHeight: Math.max(Style.rowMinHeight, shakeRow.implicitHeight + 22)
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border

			RowLayout {
				id: shakeRow
				anchors {
					left: parent.left
					right: parent.right
					verticalCenter: parent.verticalCenter
					leftMargin: 14
					rightMargin: 10
				}
				spacing: 10

				ColumnLayout {
					Layout.fillWidth: true
					spacing: 2

					Text {
						Layout.fillWidth: true
						text: qsTr("Shake to play")
						color: Style.textPrimary
						font.pixelSize: Style.fontTitle
						font.bold: true
					}
					Text {
						Layout.fillWidth: true
						text: qsTr("Shake the phone to play the armed mode once")
						color: Style.textSecondary
						font.pixelSize: Style.fontBody
						wrapMode: Text.Wrap
					}
				}

				TogglePill {
					checked: ringctl.sensorOn
					onToggled: function(nextChecked) { ringctl.sensorSet(nextChecked); }
				}
			}
		}
	}
}
