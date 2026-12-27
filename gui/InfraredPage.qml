// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
	id: page
	title: qsTr("Infrared")
	readonly property string code: infrared.preview(input.text)
	property bool showStatus: false
	onVisibleChanged: if (!visible) infrared.stop()
	Component.onDestruction: infrared.stop()

	FormCard.FormHeader { title: qsTr("Morse message") }
	FormCard.FormCard {
		ColumnLayout {
			Layout.fillWidth: true
			Layout.margins: Kirigami.Units.largeSpacing
			spacing: Kirigami.Units.mediumSpacing
			Controls.TextField {
				id: input
				Layout.fillWidth: true
				text: "SOS"
				placeholderText: qsTr("Enter a message")
				Accessible.name: qsTr("Morse message")
				maximumLength: 64
				readOnly: infrared.sending
				inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhPreferUppercase
				onTextEdited: page.showStatus = false
			}
			Controls.Label {
				Layout.fillWidth: true
				wrapMode: Text.Wrap
				text: qsTr("Use A–Z and 0–9, or type dots and dashes. In Morse, separate letters with spaces and words with /.")
			}
		}
	}
	FormCard.FormHeader { title: qsTr("Preview") }
	FormCard.FormCard {
		ColumnLayout {
			Layout.fillWidth: true
			Layout.margins: Kirigami.Units.largeSpacing
			spacing: Kirigami.Units.largeSpacing
			Controls.Label {
				Layout.fillWidth: true
				wrapMode: Text.Wrap
				font.family: "monospace"
				font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.4
				text: page.code || "—"
			}
			Controls.Label {
				Layout.fillWidth: true
				wrapMode: Text.Wrap
				text: page.code ? qsTr("38 kHz  ·  Dot 0.1 s  ·  Dash 0.3 s")
					: qsTr("Enter text or Morse code without mixing the two.")
			}
			Controls.ProgressBar {
				Layout.fillWidth: true
				visible: infrared.sending
				value: infrared.progress / 100
			}
			Controls.Button {
				Layout.fillWidth: true
				highlighted: true
				enabled: infrared.sending || page.code.length > 0
				text: infrared.sending ? qsTr("Stop") : qsTr("Send infrared")
				icon.name: infrared.sending ? "media-playback-stop" : "media-playback-start"
				onClicked: {
					Qt.inputMethod.hide()
					page.showStatus = true
					if (infrared.sending) infrared.stop()
					else infrared.send(input.text)
				}
			}
			Controls.Label {
				Layout.fillWidth: true
				visible: page.showStatus
				wrapMode: Text.Wrap
				text: infrared.status
			}
		}
	}
}
