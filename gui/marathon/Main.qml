// SPDX-License-Identifier: GPL-3.0-or-later
// Main.qml — Meizu20-Tools standalone QtQuick shell for Marathon OS.
// Zero Kirigami/KF6/Silica dependencies; sizes in logical dp (scaled natively
// by Marathon's wp_fractional_scale_v1).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

ApplicationWindow {
	id: root

	width: 432
	height: 880
	visible: true
	title: qsTr("Meizu20-Tools")
	color: Style.bg

	Shortcut {
		sequences: [StandardKey.Back, "Escape"]
		enabled: stack.depth > 1
		onActivated: stack.pop()
	}

	header: Rectangle {
		id: topBar
		height: Style.headerHeight
		color: Style.headerBg

		RowLayout {
			anchors.fill: parent
			anchors.leftMargin: stack.depth > 1 ? 4 : Style.margin
			anchors.rightMargin: Style.margin
			spacing: 4

			Item {
				visible: stack.depth > 1
				Layout.preferredWidth: 44
				Layout.preferredHeight: 44

				Rectangle {
					anchors.fill: parent
					anchors.margins: 4
					radius: 10
					color: backArea.pressed ? Style.cardPressed : "transparent"
				}
				Text {
					anchors.centerIn: parent
					text: "‹"
					color: Style.accent
					font.pixelSize: 28
					font.bold: true
					bottomPadding: 2
				}
				MouseArea {
					id: backArea
					anchors.fill: parent
					onClicked: stack.pop()
				}
			}

			Text {
				Layout.fillWidth: true
				text: stack.currentItem && stack.currentItem.pageTitle
					? stack.currentItem.pageTitle
					: qsTr("Meizu20-Tools")
				color: Style.textPrimary
				font.pixelSize: Style.fontHeader
				font.bold: true
				elide: Text.ElideRight
			}
		}

		Rectangle {
			anchors.left: parent.left
			anchors.right: parent.right
			anchors.bottom: parent.bottom
			height: 1
			color: Style.divider
		}
	}

	StackView {
		id: stack
		anchors.fill: parent
		initialItem: menuPage
	}

	Component {
		id: menuPage

		Flickable {
			id: menuRoot
			readonly property string pageTitle: qsTr("Meizu20-Tools")
			contentWidth: width
			contentHeight: menuCol.implicitHeight + Style.margin * 2
			clip: true

			readonly property var entries: [
				{
					title: Qt.locale().name.startsWith("zh") ? "整机自检" : "Device self-check",
					desc: Qt.locale().name.startsWith("zh") ? "日常自检与装机验收" : "Daily checks and installation verification",
					badge: "CHK",
					page: "SelfCheckView.qml"
				},
				{
					title: qsTr("Light Show"),
					desc: ringctl.bootMode === "off"
						? qsTr("Boot LED animation off")
						: qsTr("Boot LED animation: %1").arg(ringctl.bootMode),
					badge: "LED",
					page: "LightShowPage.qml"
				},
				{
					title: qsTr("GNSS & Compass"),
					desc: qsTr("Position, GPS switch, compass"),
					badge: "GPS",
					page: "GnssPage.qml"
				},
				{
					title: qsTr("Network"),
					desc: qsTr("IP addresses, route and DNS"),
					badge: "NET",
					page: "NetworkPage.qml"
				}
			]

			ColumnLayout {
				id: menuCol
				anchors {
					top: parent.top
					left: parent.left
					right: parent.right
					margins: Style.margin
				}
				spacing: Style.gap

				Rectangle {
					Layout.fillWidth: true
					implicitHeight: cardCol.implicitHeight
					radius: Style.radius
					color: Style.cardBg
					border.width: 1
					border.color: Style.border
					clip: true

					ColumnLayout {
						id: cardCol
						anchors.left: parent.left
						anchors.right: parent.right
						spacing: 0

						Repeater {
							model: menuRoot.entries

							Item {
								id: row
								required property int index
								required property var modelData

								Layout.fillWidth: true
								implicitHeight: Math.max(Style.rowMinHeight, rowInner.implicitHeight + 24)

								Rectangle {
									anchors.fill: parent
									color: rowMouse.pressed ? Style.cardPressed : "transparent"
								}

								RowLayout {
									id: rowInner
									anchors {
										left: parent.left
										right: parent.right
										verticalCenter: parent.verticalCenter
										leftMargin: 14
										rightMargin: 14
									}
									spacing: 12

									Rectangle {
										Layout.preferredWidth: 40
										Layout.preferredHeight: 40
										radius: 10
										color: Style.infoBg
										border.width: 1
										border.color: Style.accentDim

										Text {
											anchors.centerIn: parent
											text: row.modelData.badge
											color: Style.accent
											font.pixelSize: 11
											font.bold: true
										}
									}

									ColumnLayout {
										Layout.fillWidth: true
										spacing: 3

										Text {
											Layout.fillWidth: true
											text: row.modelData.title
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

									Text {
										text: "›"
										color: Style.textMuted
										font.pixelSize: 22
									}
								}

								Rectangle {
									visible: row.index < menuRoot.entries.length - 1
									anchors.left: parent.left
									anchors.right: parent.right
									anchors.leftMargin: 66
									anchors.bottom: parent.bottom
									height: 1
									color: Style.divider
								}

								MouseArea {
									id: rowMouse
									anchors.fill: parent
									onClicked: stack.push(Qt.resolvedUrl(row.modelData.page))
								}
							}
						}
					}
				}
			}
		}
	}

	Component.onCompleted: ringctl.refresh()
}
