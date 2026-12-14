// SPDX-License-Identifier: GPL-3.0-or-later
// GnssPage.qml — Location switch + live compass + bubble levels + WGS-84 &
// GCJ-02 readouts (Marathon standalone QtQuick frontend).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

Flickable {
	id: page

	readonly property string pageTitle: qsTr("GNSS & Compass")
	contentWidth: width
	contentHeight: col.implicitHeight + Style.margin * 2
	clip: true

	Component.onCompleted: gnssctl.pageOpened()
	Component.onDestruction: gnssctl.pageClosed()

	function outOfChina(lat, lon) {
		return !(lon > 73.66 && lon < 135.05 && lat > 3.86 && lat < 53.55);
	}
	function transformLat(x, y) {
		var ret = -100.0 + 2.0 * x + 3.0 * y + 0.2 * y * y
			+ 0.1 * x * y + 0.2 * Math.sqrt(Math.abs(x));
		ret += (20.0 * Math.sin(6.0 * x * Math.PI)
			+ 20.0 * Math.sin(2.0 * x * Math.PI)) * 2.0 / 3.0;
		ret += (20.0 * Math.sin(y * Math.PI)
			+ 40.0 * Math.sin(y / 3.0 * Math.PI)) * 2.0 / 3.0;
		ret += (160.0 * Math.sin(y / 12.0 * Math.PI)
			+ 320.0 * Math.sin(y * Math.PI / 30.0)) * 2.0 / 3.0;
		return ret;
	}
	function transformLon(x, y) {
		var ret = 300.0 + x + 2.0 * y + 0.1 * x * x
			+ 0.1 * x * y + 0.1 * Math.sqrt(Math.abs(x));
		ret += (20.0 * Math.sin(6.0 * x * Math.PI)
			+ 20.0 * Math.sin(2.0 * x * Math.PI)) * 2.0 / 3.0;
		ret += (20.0 * Math.sin(x * Math.PI)
			+ 40.0 * Math.sin(x / 3.0 * Math.PI)) * 2.0 / 3.0;
		ret += (150.0 * Math.sin(x / 12.0 * Math.PI)
			+ 300.0 * Math.sin(x / 30.0 * Math.PI)) * 2.0 / 3.0;
		return ret;
	}
	function wgs2gcj(lat, lon) {
		if (outOfChina(lat, lon))
			return { lat: lat, lon: lon, inChina: false };
		var a = 6378245.0;
		var ee = 0.00669342162296594323;
		var dLat = transformLat(lon - 105.0, lat - 35.0);
		var dLon = transformLon(lon - 105.0, lat - 35.0);
		var radLat = lat / 180.0 * Math.PI;
		var magic = 1 - ee * Math.sin(radLat) * Math.sin(radLat);
		var sqrtMagic = Math.sqrt(magic);
		dLat = (dLat * 180.0) / ((a * (1 - ee)) / (magic * sqrtMagic) * Math.PI);
		dLon = (dLon * 180.0) / (a / sqrtMagic * Math.cos(radLat) * Math.PI);
		return { lat: lat + dLat, lon: lon + dLon, inChina: true };
	}
	readonly property var gcj: gnssctl.fix
		? wgs2gcj(gnssctl.lat, gnssctl.lon)
		: ({ lat: NaN, lon: NaN, inChina: false })

	function cardinal(deg) {
		var names = ["N", "NE", "E", "SE", "S", "SW", "W", "NW"];
		return names[Math.round((((deg % 360) + 360) % 360) / 45) % 8];
	}

	component KeyValueRow: Item {
		id: kv
		property string label: ""
		property string value: ""
		property bool showDivider: true

		Layout.fillWidth: true
		implicitHeight: kvCol.implicitHeight + 20

		ColumnLayout {
			id: kvCol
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
				text: kv.label
				color: Style.textSecondary
				font.pixelSize: Style.fontCaption
			}
			Text {
				Layout.fillWidth: true
				text: kv.value
				color: Style.textPrimary
				font.pixelSize: Style.fontTitle
				wrapMode: Text.Wrap
			}
		}

		Rectangle {
			visible: kv.showDivider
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

		// ---- GPS switch ----
		Rectangle {
			Layout.fillWidth: true
			implicitHeight: Math.max(Style.rowMinHeight, gpsRow.implicitHeight + 22)
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border

			RowLayout {
				id: gpsRow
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
						text: qsTr("Location / GPS")
						color: Style.textPrimary
						font.pixelSize: Style.fontTitle
						font.bold: true
					}
					Text {
						Layout.fillWidth: true
						text: gnssctl.gpsOn
							? qsTr("On — GNSS engine active")
							: qsTr("Off — GPS engine shut down")
						color: Style.textSecondary
						font.pixelSize: Style.fontBody
						wrapMode: Text.Wrap
					}
				}

				TogglePill {
					checked: gnssctl.gpsOn
					onToggled: function(nextChecked) { gnssctl.setGps(nextChecked); }
				}
			}
		}

		// ---- GPS status banner ----
		Rectangle {
			Layout.fillWidth: true
			implicitHeight: gpsBanner.implicitHeight + 22
			radius: Style.radius
			color: !gnssctl.gpsOn ? Style.warningBg
				: gnssctl.fix ? Style.positiveBg
				: Style.infoBg
			border.width: 1
			border.color: !gnssctl.gpsOn ? Style.warning
				: gnssctl.fix ? Style.positive
				: Style.accentDim

			Text {
				id: gpsBanner
				anchors {
					left: parent.left
					right: parent.right
					verticalCenter: parent.verticalCenter
					margins: 14
				}
				text: !gnssctl.gpsOn ? qsTr("GPS is off")
					: gnssctl.fix ? qsTr("Position fix acquired")
					: (gnssctl.notice !== "" ? gnssctl.notice
						: qsTr("Searching for satellites — a fix needs a view of the sky"))
				color: Style.textPrimary
				font.pixelSize: Style.fontBody
				wrapMode: Text.Wrap
			}
		}

		// ---- Compass + spirit levels ----
		Rectangle {
			Layout.fillWidth: true
			implicitHeight: compassArea.height + 24
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border

			Item {
				id: compassArea
				anchors {
					top: parent.top
					left: parent.left
					right: parent.right
					margins: 12
				}
				readonly property real sideW: 22
				readonly property real bottomH: 22
				readonly property real gap: 8
				readonly property real dialSize: Math.max(150,
					Math.min(width - sideW - gap, 240))
				height: dialSize + bottomH + gap

				CompassDial {
					id: dial
					width: compassArea.dialSize
					height: width
					anchors.top: parent.top
					anchors.horizontalCenter: parent.horizontalCenter
					anchors.horizontalCenterOffset: (compassArea.sideW + compassArea.gap) / 2
					target: gnssctl.compassReady ? gnssctl.heading : 0
					velocity: gnssctl.headingVel
					available: gnssctl.compassReady
				}

				BubbleLevel {
					vertical: true
					width: compassArea.sideW
					height: dial.height
					anchors.left: parent.left
					anchors.verticalCenter: dial.verticalCenter
					angle: gnssctl.pitch
				}

				BubbleLevel {
					width: dial.width
					height: compassArea.bottomH
					anchors.bottom: parent.bottom
					anchors.horizontalCenter: dial.horizontalCenter
					angle: gnssctl.roll
				}
			}
		}

		Rectangle {
			visible: !gnssctl.compassReady
			Layout.fillWidth: true
			implicitHeight: noCompassText.implicitHeight + 20
			radius: Style.radius
			color: Style.infoBg
			border.width: 1
			border.color: Style.accentDim

			Text {
				id: noCompassText
				anchors {
					left: parent.left
					right: parent.right
					verticalCenter: parent.verticalCenter
					margins: 14
				}
				text: qsTr("Compass sensor not ready")
				color: Style.textPrimary
				font.pixelSize: Style.fontBody
			}
		}

		Text {
			Layout.fillWidth: true
			Layout.leftMargin: 4
			text: qsTr("ABOUT THE COMPASS")
			color: Style.textSecondary
			font.pixelSize: Style.fontSection
			font.bold: true
			font.letterSpacing: 1
		}

		Rectangle {
			Layout.fillWidth: true
			implicitHeight: calNote.implicitHeight + 24
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border

			Text {
				id: calNote
				anchors {
					left: parent.left
					right: parent.right
					verticalCenter: parent.verticalCenter
					margins: 14
				}
				text: qsTr("This is the magnetometer heading the sensor hub reports. If it looks off by a constant amount, wave the phone in a figure-8 (or turn it once around all three axes) — that lets the sensor cancel its own magnetic bias. Keep it away from magnets, speakers and other phones while reading.")
				color: Style.textSecondary
				font.pixelSize: Style.fontBody
				wrapMode: Text.Wrap
			}
		}

		// ---- WGS-84 ----
		Text {
			Layout.fillWidth: true
			Layout.leftMargin: 4
			text: qsTr("POSITION · WGS-84 (RAW GNSS DATUM)")
			color: Style.textSecondary
			font.pixelSize: Style.fontSection
			font.bold: true
			font.letterSpacing: 1
		}

		Rectangle {
			Layout.fillWidth: true
			implicitHeight: wgsCol.implicitHeight
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border

			ColumnLayout {
				id: wgsCol
				anchors.left: parent.left
				anchors.right: parent.right
				spacing: 0

				KeyValueRow {
					label: qsTr("Latitude")
					value: gnssctl.fix ? gnssctl.lat.toFixed(6) + "°" : "—"
				}
				KeyValueRow {
					label: qsTr("Longitude")
					value: gnssctl.fix ? gnssctl.lon.toFixed(6) + "°" : "—"
				}
				KeyValueRow {
					label: qsTr("Altitude")
					value: gnssctl.fix ? Math.round(gnssctl.alt) + " m" : "—"
				}
				KeyValueRow {
					label: qsTr("Satellites")
					value: gnssctl.fix ? String(gnssctl.sats) : "—"
				}
				KeyValueRow {
					label: qsTr("Constellations")
					value: !gnssctl.gpsOn ? qsTr("— GPS off")
						: gnssctl.svReady ? gnssctl.constellations
						: qsTr("listening for satellite info…")
				}
				KeyValueRow {
					label: qsTr("Accuracy")
					value: gnssctl.fix && gnssctl.accuracy > 0
						? "±" + Math.round(gnssctl.accuracy) + " m" : "—"
				}
				KeyValueRow {
					label: qsTr("Updated")
					value: gnssctl.fix ? gnssctl.updated : "—"
					showDivider: false
				}
			}
		}

		// ---- GCJ-02 ----
		Text {
			Layout.fillWidth: true
			Layout.leftMargin: 4
			text: qsTr("POSITION · GCJ-02 (CHINA MAP APPS)")
			color: Style.textSecondary
			font.pixelSize: Style.fontSection
			font.bold: true
			font.letterSpacing: 1
		}

		Rectangle {
			Layout.fillWidth: true
			implicitHeight: gcjCol.implicitHeight
			radius: Style.radius
			color: Style.cardBg
			border.width: 1
			border.color: Style.border

			ColumnLayout {
				id: gcjCol
				anchors.left: parent.left
				anchors.right: parent.right
				spacing: 0

				KeyValueRow {
					label: qsTr("Latitude")
					value: gnssctl.fix && page.gcj.inChina
						? page.gcj.lat.toFixed(6) + "°" : "—"
				}
				KeyValueRow {
					label: qsTr("Longitude")
					value: gnssctl.fix && page.gcj.inChina
						? page.gcj.lon.toFixed(6) + "°" : "—"
				}
				KeyValueRow {
					label: qsTr("Datum offset")
					value: !gnssctl.fix ? qsTr("no fix")
						: page.gcj.inChina
							? qsTr("China: WGS-84 + GCJ-02 offset applied")
							: qsTr("outside China: no offset, same as WGS-84")
				}
				KeyValueRow {
					label: qsTr("Heading")
					value: gnssctl.compassReady
						? Math.round(gnssctl.heading) + "° " + page.cardinal(gnssctl.heading)
						: qsTr("compass not ready")
					showDivider: false
				}
			}
		}
	}
}
