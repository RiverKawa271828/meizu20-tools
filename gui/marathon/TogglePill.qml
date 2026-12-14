// SPDX-License-Identifier: GPL-3.0-or-later
// TogglePill.qml — Declarative mobile toggle switch with generous touch hitbox.
// Emits toggled(nextChecked) without breaking external declarative `checked`
// bindings (safe for confirmation-gated or async backend state).
pragma ComponentBehavior: Bound
import QtQuick
import "Style.js" as Style

Item {
	id: root

	property bool checked: false
	signal toggled(bool nextChecked)

	implicitWidth: 56
	implicitHeight: 44

	Rectangle {
		id: track
		width: 50
		height: 30
		radius: 15
		anchors.centerIn: parent
		color: root.checked ? Style.accent : "#2d3240"
		border.width: root.checked ? 0 : 1
		border.color: "#3f4659"
		opacity: root.enabled ? 1.0 : 0.45

		Behavior on color { ColorAnimation { duration: 140 } }

		Rectangle {
			width: 24
			height: 24
			radius: 12
			anchors.verticalCenter: parent.verticalCenter
			x: root.checked ? track.width - width - 3 : 3
			color: root.checked ? "#06131c" : Style.textPrimary

			Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
		}
	}

	MouseArea {
		anchors.fill: parent
		enabled: root.enabled
		onClicked: function(mouse) {
			mouse.accepted = true;
			root.toggled(!root.checked);
		}
	}
}
