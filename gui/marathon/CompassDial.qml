// SPDX-License-Identifier: GPL-3.0-or-later
// CompassDial.qml — Smooth tilt-compensated compass dial (Marathon standalone
// QtQuick frontend, zero Kirigami/Silica dependencies).
// Uses an 8 ms wall-clock Timer (not FrameAnimation) with angular-velocity
// feed-forward so the rose turns fluidly between 25 Hz libssc samples.
pragma ComponentBehavior: Bound
import QtQuick
import "Style.js" as Style

Item {
	id: root

	property real target: 0
	property real velocity: 0
	property bool available: true

	property real disp: 0
	readonly property real diameter: Math.max(80, Math.min(width, height) - 24)
	readonly property real labelRadius: diameter * 0.36

	function shortest(a, b) {
		var d = (a - b) % 360;
		if (d > 180) d -= 360;
		if (d < -180) d += 360;
		return d;
	}
	function normalize(a) { return ((a % 360) + 360) % 360; }
	function cardinalName(deg) {
		var names = ["N", "NE", "E", "SE", "S", "SW", "W", "NW"];
		return names[Math.round((((deg % 360) + 360) % 360) / 45) % 8];
	}

	Component.onCompleted: disp = target

	Timer {
		interval: 8
		running: root.visible
		repeat: true
		onTriggered: {
			var dt = interval / 1000;
			if (dt > 0.05) dt = 0.05;
			var err = root.shortest(root.target, root.disp);
			var step = root.velocity * dt + err * Math.min(1, dt * 14);
			root.disp = root.normalize(root.disp + step);
			if (Math.abs(err) < 0.03 && Math.abs(root.velocity) < 1)
				root.disp = root.target;
		}
	}

	Item {
		id: rose
		anchors.fill: parent
		rotation: -root.disp

		Canvas {
			id: ticks
			anchors.centerIn: parent
			width: root.diameter
			height: width
			onWidthChanged: requestPaint()
			onHeightChanged: requestPaint()
			onPaint: {
				var ctx = getContext("2d");
				ctx.reset();
				var c = width / 2, r = width / 2 - 1;
				ctx.beginPath();
				ctx.arc(c, c, r, 0, 2 * Math.PI);
				ctx.fillStyle = Style.surfaceAlt;
				ctx.fill();
				ctx.lineWidth = 1.5;
				ctx.strokeStyle = Style.border;
				ctx.stroke();
				for (var i = 0; i < 72; ++i) {
					var a = i * 5 * Math.PI / 180;
					var major = (i % 18) === 0;
					var mid = (i % 9) === 0;
					var outer = r - 4;
					var inner = r - (major ? 16 : mid ? 11 : 6);
					ctx.beginPath();
					ctx.moveTo(c + Math.sin(a) * inner, c - Math.cos(a) * inner);
					ctx.lineTo(c + Math.sin(a) * outer, c - Math.cos(a) * outer);
					ctx.lineWidth = major ? 2.5 : mid ? 1.5 : 1;
					ctx.strokeStyle = major ? Style.textPrimary : Style.textMuted;
					ctx.stroke();
				}
			}
		}

		Repeater {
			model: ["N", "NE", "E", "SE", "S", "SW", "W", "NW"]
			Text {
				required property int index
				required property string modelData
				readonly property real angle: (index / 8) * 2 * Math.PI
				readonly property bool cardinal: (index % 2) === 0
				rotation: root.disp
				text: modelData
				color: index === 0 ? Style.northRed : Style.textPrimary
				opacity: cardinal ? 1.0 : 0.72
				font.pixelSize: cardinal ? 18 : 13
				font.bold: true
				anchors.centerIn: parent
				anchors.verticalCenterOffset: -Math.cos(angle) * root.labelRadius
				anchors.horizontalCenterOffset: Math.sin(angle) * root.labelRadius
			}
		}
	}

	// fixed top heading pointer (pure Canvas — no external icon theme needed)
	Canvas {
		width: 16
		height: 12
		anchors {
			top: parent.top
			horizontalCenter: parent.horizontalCenter
			topMargin: Math.max(0, (parent.height - root.diameter) / 2 - 2)
		}
		onPaint: {
			var ctx = getContext("2d");
			ctx.reset();
			ctx.beginPath();
			ctx.moveTo(width / 2, 0);
			ctx.lineTo(width, height);
			ctx.lineTo(0, height);
			ctx.closePath();
			ctx.fillStyle = Style.accent;
			ctx.fill();
		}
	}

	Column {
		anchors.centerIn: parent
		spacing: 2

		Text {
			anchors.horizontalCenter: parent.horizontalCenter
			text: root.available ? Math.round(root.disp) + "°" : "—"
			color: Style.textPrimary
			font.pixelSize: 30
			font.bold: true
		}
		Text {
			anchors.horizontalCenter: parent.horizontalCenter
			visible: root.available
			text: root.cardinalName(root.disp)
			color: Style.textSecondary
			font.pixelSize: 14
			font.bold: true
		}
	}
}
