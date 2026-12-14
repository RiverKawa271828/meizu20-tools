// SPDX-License-Identifier: GPL-3.0-or-later
// BubbleLevel.qml — Two-axis spirit level fed by the accelerometer (Marathon
// standalone QtQuick frontend, zero Kirigami/Silica dependencies).
pragma ComponentBehavior: Bound
import QtQuick
import "Style.js" as Style

Item {
	id: level

	property bool vertical: false
	property real angle: 0          // degrees, signed, from the accelerometer
	property real range: 45         // degrees at the end of the tube
	readonly property real fraction: Math.max(-1, Math.min(1, angle / range))

	implicitWidth: vertical ? 24 : 200
	implicitHeight: vertical ? 200 : 24

	Rectangle {
		id: tube
		anchors.centerIn: parent
		width: level.vertical ? 16 : parent.width
		height: level.vertical ? parent.height : 16
		radius: Math.min(width, height) / 2
		color: Style.surfaceAlt
		border.width: 1
		border.color: Style.border
	}

	// centre mark = "level"
	Rectangle {
		width: level.vertical ? tube.width * 0.7 : 1
		height: level.vertical ? 1 : tube.height * 0.7
		anchors.centerIn: tube
		color: Style.textMuted
		opacity: 0.8
	}

	Rectangle {
		id: bubble
		width: Math.min(tube.width, tube.height) * 0.78
		height: width
		radius: width / 2
		color: Style.accent
		opacity: 0.9
		x: level.vertical
			? tube.x + (tube.width - width) / 2
			: tube.x + (tube.width - width) / 2
				+ level.fraction * (tube.width - width) / 2
		// vertical tube is inverted against raw pitch sign: raising top edge
		// moves the bubble up (calibrated on-device 2026-12-01)
		y: level.vertical
			? tube.y + (tube.height - height) / 2
				+ level.fraction * (tube.height - height) / 2
			: tube.y + (tube.height - height) / 2
	}
}
