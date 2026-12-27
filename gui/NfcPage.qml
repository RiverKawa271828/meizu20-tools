// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
	id: page
	title: qsTr("NFC")
	readonly property var card: nfcctl.card
	readonly property bool detected: !!card.type

	onVisibleChanged: nfcctl.observe(visible)
	Component.onCompleted: nfcctl.observe(visible)
	Component.onDestruction: if (visible) nfcctl.observe(false)

	FormCard.FormCard {
		// NearDevil is optional. Keep navigation working without its QML plugin.
		Loader {
			id: nfcSwitch
			Layout.fillWidth: true
			source: Qt.resolvedUrl("NfcSwitch.qml")
			visible: status === Loader.Ready
		}
		FormCard.FormTextDelegate {
			visible: nfcSwitch.status === Loader.Error
			text: qsTr("NFC controls unavailable")
			description: qsTr("The NearDevil plugin for Plasma could not be loaded.")
		}
	}

	FormCard.FormCard {
		visible: !page.detected && !nfcctl.failed && (nfcSwitch.item?.enabled ?? false)
		FormCard.FormTextDelegate {
			text: qsTr("Reading a tag")
			description: qsTr("Turn on NFC and hold a tag near the upper back of the phone. NFC stays on when you leave this page.")
		}
	}

	Kirigami.InlineMessage {
		Layout.fillWidth: true
		visible: nfcctl.failed
		type: Kirigami.MessageType.Warning
		text: qsTr("Could not access the NFC reader. Reopen this page to retry.")
	}

	FormCard.FormHeader {
		visible: page.detected
		title: qsTr("Last detected card")
	}
	FormCard.FormCard {
		visible: page.detected
		FormCard.FormTextDelegate {
			text: page.card.type ?? ""
			description: page.card.atqa ? "ATQA  " + page.card.atqa + "     SAK  " + page.card.sak : ""
		}
		FormCard.FormButtonDelegate {
			visible: !!page.card.uid
			text: qsTr("Copy UID")
			description: page.card.uid ?? ""
			icon.name: "edit-copy"
			onClicked: {
				nfcctl.copyUid()
				applicationWindow().showPassiveNotification(qsTr("UID copied"))
			}
		}
	}

	FormCard.FormHeader {
		visible: page.detected
		title: qsTr("NDEF content")
	}
	FormCard.FormCard {
		visible: page.detected
		FormCard.FormTextDelegate {
			visible: nfcctl.records.length === 0
			text: qsTr("No readable NDEF records")
			description: page.card.classic
				? qsTr("Classic sectors require authentication. Remove the card and toggle NFC off and on before scanning another card.")
				: qsTr("The card may be empty, protected or unsupported.")
		}
		Repeater {
			model: nfcctl.records
			Controls.Label {
				required property string modelData
				Layout.fillWidth: true
				padding: Kirigami.Units.largeSpacing
				wrapMode: Text.Wrap
				textFormat: Text.PlainText
				text: modelData
			}
		}
	}
}
