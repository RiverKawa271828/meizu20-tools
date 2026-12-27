// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Item {
	FingerprintRing {
		width: parent.width * 190 / 1080
		anchors.horizontalCenter: parent.horizontalCenter
		y: parent.height * 1796 / 2400 - height / 2
		border.color: "#47dfcf"
		opacity: 0.85
	}
}
