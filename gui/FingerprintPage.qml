// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.ScrollablePage {
	id: page
	title: qsTr("Fingerprints")
	readonly property var ids: ["right-thumb", "right-index-finger", "right-middle-finger",
		"right-ring-finger", "right-little-finger", "left-thumb", "left-index-finger",
		"left-middle-finger", "left-ring-finger", "left-little-finger"]
	readonly property var names: [qsTr("Right thumb"), qsTr("Right index"), qsTr("Right middle"),
		qsTr("Right ring"), qsTr("Right little"), qsTr("Left thumb"), qsTr("Left index"),
		qsTr("Left middle"), qsTr("Left ring"), qsTr("Left little")]
	property var saved: []
	property bool ready: false
	property bool busy: false
	property bool cancelling: false
	property int steps: 0
	property string message: ""
	property string hint: ""
	property bool retry: false

	property bool unlocking: fingerprint.unlockEnabled()
	property bool switching: false

	Component.onCompleted: fingerprint.refresh()
	Component.onDestruction: if (busy && fingerprint) fingerprint.cancel()
	Connections {
		target: fingerprint
		function onToggleFinished(success) {
			page.unlocking = fingerprint.unlockEnabled()
			unlockSwitch.checked = page.unlocking
			page.switching = false
			page.message = success ? qsTr("Applies the next time you lock the screen.")
				: qsTr("Could not change fingerprint unlock.")
		}
		function onListed(ok, fingers) {
			page.ready = ok
			page.saved = fingers
			if (!ok) page.message = qsTr("Cannot read fingerprints. Reopen this page to retry.")
		}
		function onResult(line) {
			page.retry = line !== "enroll-stage-passed" && line !== "enroll-completed"
			if (line === "enroll-stage-passed") page.steps++
			page.hint = page.retry ? qsTr("Lift and try again") : qsTr("Lift, then press again")
		}
		function onFinished(success) {
			page.busy = false
			page.message = success ? qsTr("Fingerprint saved. Lock the screen to try it.")
				: page.cancelling ? qsTr("Enrollment cancelled.") : qsTr("Fingerprint not saved. Try again.")
			fingerprint.refresh()
		}
	}
	ColumnLayout {
		spacing: Kirigami.Units.largeSpacing
		Controls.SwitchDelegate {
			id: unlockSwitch
			Layout.fillWidth: true
			text: qsTr("Fingerprint unlock")
			checked: page.unlocking
			enabled: !page.switching && !page.busy
			onClicked: {
				page.switching = true
				fingerprint.setUnlockEnabled(!page.unlocking)
			}
		}
		Controls.Label {
			text: !page.unlocking ? qsTr("Use your PIN or password to unlock. Saved fingerprints are kept.")
				: qsTr("Choose a finger to unlock the screen. Confirm your password, then press the ring.")
			wrapMode: Text.Wrap
			Layout.fillWidth: true
		}
		Controls.Label {
			text: page.message
			visible: text.length > 0
			wrapMode: Text.Wrap
			Layout.fillWidth: true
		}
		Repeater {
			model: page.names
			delegate: Controls.ItemDelegate {
				required property int index
				required property string modelData
				readonly property bool enrolled: page.saved.includes(page.ids[index])
				Layout.fillWidth: true
				text: enrolled ? qsTr("%1 · Enrolled").arg(modelData) : modelData
				icon.name: enrolled ? "dialog-ok" : "list-add"
				enabled: page.unlocking && !page.switching && page.ready && !enrolled && page.saved.length < 5
				onClicked: {
					page.steps = 0
					page.retry = page.cancelling = page.ready = false
					page.hint = qsTr("Press the ring for 2–3 seconds, then lift")
					page.busy = true
					fingerprint.enroll(page.ids[index])
				}
			}
		}
	}

	Window {
		id: scan
		visibility: page.busy ? Window.FullScreen : Window.Hidden
		color: "#101820"
		title: page.title
		function cancel() {
			page.cancelling = true
			fingerprint.cancel()
		}
		onClosing: event => {
			event.accepted = !page.busy
			if (page.busy) cancel()
		}
		Column {
			anchors.horizontalCenter: parent.horizontalCenter
			y: scan.height * 0.18
			width: scan.width * 0.84
			spacing: 18
			Text {
				anchors.horizontalCenter: parent.horizontalCenter
				color: "white"
				font.pixelSize: 30
				text: page.steps + " / 8"
			}
			Controls.ProgressBar {
				width: parent.width
				to: 8
				value: page.steps
			}
			Text {
				width: parent.width
				color: "white"
				wrapMode: Text.Wrap
				horizontalAlignment: Text.AlignHCenter
				text: page.cancelling ? qsTr("Cancelling…") : page.hint
			}
			Controls.Button {
				anchors.horizontalCenter: parent.horizontalCenter
				text: qsTr("Cancel")
				enabled: !page.cancelling
				onClicked: scan.cancel()
			}
		}
		// Flyme panel coordinates, shared with Marathon's Meizu 20 sensor profile.
		FingerprintRing {
			width: scan.width * 190 / 1080
			anchors.horizontalCenter: parent.horizontalCenter
			y: scan.height * 1796 / 2400 - height / 2
			border.color: page.retry ? "#ff7474" : "#47dfcf"
		}
	}
}
