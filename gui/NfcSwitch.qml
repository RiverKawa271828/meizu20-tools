// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.plasma.private.nfc as Nfc

FormCard.FormSwitchDelegate {
	text: qsTr("NFC")
	enabled: Nfc.Controller.available
	// A discovered tag may stop polling while the radio stays powered.
	// Keep the switch operable so the user can still turn NFC off.
	readonly property bool requested: Nfc.Controller.state === Nfc.Controller.Active
		|| Nfc.Controller.state === Nfc.Controller.Activating
	checked: enabled && requested
	description: !enabled ? qsTr("NFC reader unavailable")
		: Nfc.Controller.state === Nfc.Controller.Active ? qsTr("Scanning for NFC tags")
		: requested ? qsTr("On") : qsTr("Off")
	onToggled: {
		if (checked)
			Nfc.Controller.activate()
		else
			Nfc.Controller.deactivate()
		checked = Qt.binding(() => enabled && requested)
	}
}
