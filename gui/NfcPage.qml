// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
	title: qsTr("NFC")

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
		visible: nfcSwitch.item?.enabled ?? false
		FormCard.FormTextDelegate {
			text: qsTr("Reading a tag")
			description: qsTr("Turn on NFC and hold a tag near the upper back of the phone. NFC stays on when you leave this page.")
		}
	}
}
