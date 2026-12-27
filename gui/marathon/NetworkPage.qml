// SPDX-License-Identifier: GPL-3.0-or-later
// NetworkPage.qml — Interfaces, default route and DNS (Marathon standalone
// QtQuick frontend).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

Flickable {
	id: page
	readonly property bool watching: visible && Qt.application.state === Qt.ApplicationActive
	onWatchingChanged: if (netctl) netctl.watch(page, watching)
	Component.onCompleted: if (netctl) netctl.watch(page, watching)
	Component.onDestruction: if (netctl) netctl.watch(page, false)

	readonly property string pageTitle: qsTr("Network")
	contentWidth: width
	contentHeight: col.implicitHeight + Style.margin * 2
	clip: true

	component InfoRow: Item {
		id: ir
		property string label: ""
		property string value: ""
		property bool showDivider: true

		Layout.fillWidth: true
		implicitHeight: irCol.implicitHeight + 20

		ColumnLayout {
			id: irCol
			anchors {
				left: parent.left
				right: parent.right
				verticalCenter: parent.verticalCenter
				leftMargin: 14
				rightMargin: 14
			}
			spacing: 2

			Text {
				Layout.fillWidth: true
				text: ir.label
				color: Style.textSecondary
				font.pixelSize: Style.fontCaption
			}
			Text {
				Layout.fillWidth: true
				text: ir.value
				color: Style.textPrimary
				font.pixelSize: Style.fontTitle
				wrapMode: Text.Wrap
			}
		}

		Rectangle {
			visible: ir.showDivider
			anchors.left: parent.left
			anchors.right: parent.right
			anchors.leftMargin: 14
			anchors.bottom: parent.bottom
			height: 1
			color: Style.divider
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

		Text {
			Layout.fillWidth: true
			Layout.leftMargin: 4
			text: qsTr("INTERFACES")
			color: Style.textSecondary
			font.pixelSize: Style.fontSection
			font.bold: true
			font.letterSpacing: 1
		}

		Rectangle {
			Layout.fillWidth: true
			implicitHeight: Math.max(54, ifCol.implicitHeight)
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border

			ColumnLayout {
				id: ifCol
				anchors.left: parent.left
				anchors.right: parent.right
				spacing: 0

				Text {
					visible: netctl.interfaces.length === 0
					Layout.fillWidth: true
					Layout.margins: 16
					text: qsTr("No active network interfaces")
					color: Style.textSecondary
					font.pixelSize: Style.fontBody
				}

				Repeater {
					model: netctl.interfaces

					Item {
						id: row
						required property int index
						required property var modelData

						Layout.fillWidth: true
						implicitHeight: rowCol.implicitHeight + 22

						ColumnLayout {
							id: rowCol
							anchors {
								left: parent.left
								right: parent.right
								verticalCenter: parent.verticalCenter
								leftMargin: 14
								rightMargin: 14
							}
							spacing: 3

							Text {
								Layout.fillWidth: true
								text: row.modelData.name + "  ·  " + row.modelData.state
								color: Style.textPrimary
								font.pixelSize: Style.fontTitle
								font.bold: true
							}
							Text {
								Layout.fillWidth: true
								text: "IPv4 " + (row.modelData.ipv4 !== "" ? row.modelData.ipv4 : "—")
									+ (row.modelData.ipv6 !== "" ? "\nIPv6 " + row.modelData.ipv6 : "")
									+ (row.modelData.mac !== "" ? "\nMAC " + row.modelData.mac : "")
								color: Style.textSecondary
								font.pixelSize: Style.fontBody
								wrapMode: Text.Wrap
							}
						}

						Rectangle {
							visible: row.index < netctl.interfaces.length - 1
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
			text: qsTr("ROUTE / DNS")
			color: Style.textSecondary
			font.pixelSize: Style.fontSection
			font.bold: true
			font.letterSpacing: 1
		}

		Rectangle {
			Layout.fillWidth: true
			implicitHeight: routeCol.implicitHeight
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border

			ColumnLayout {
				id: routeCol
				anchors.left: parent.left
				anchors.right: parent.right
				spacing: 0

				InfoRow {
					label: qsTr("Default route")
					value: netctl.defaultRoute !== "" ? netctl.defaultRoute : qsTr("none")
				}
				InfoRow {
					label: qsTr("DNS")
					value: netctl.dns !== "" ? netctl.dns : qsTr("none")
				}
				InfoRow {
					label: qsTr("Updated")
					value: netctl.updated
					showDivider: false
				}
			}
		}

		Button {
			id: refreshBtn
			Layout.fillWidth: true
			implicitHeight: 48
			text: qsTr("Refresh now")
			onClicked: netctl.refresh()
			background: Rectangle {
				radius: Style.radius
				color: refreshBtn.down ? Style.cardPressed : Style.cardBg
				border.width: 1
				border.color: Style.accentDim
			}
			contentItem: Text {
				text: refreshBtn.text
				color: Style.accent
				font.pixelSize: Style.fontTitle
				font.bold: true
				horizontalAlignment: Text.AlignHCenter
				verticalAlignment: Text.AlignVCenter
			}
		}
	}
}
