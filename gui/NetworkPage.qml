// SPDX-License-Identifier: GPL-3.0-or-later
// NetworkPage.qml — one screen: interfaces (WiFi / USB NCM / cellular) with
// IPv4+prefix, IPv6 and link state, then default route / DNS. Read-only:
// Read-only asynchronous ip snapshots while visible in the active app.
pragma ComponentBehavior: Bound
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
	id: page
	readonly property bool watching: visible && Qt.application.state === Qt.ApplicationActive
	onWatchingChanged: if (netctl) netctl.watch(page, watching)
	Component.onCompleted: if (netctl) netctl.watch(page, watching)
	Component.onDestruction: if (netctl) netctl.watch(page, false)
	title: qsTr("Network")

	FormCard.FormHeader { title: qsTr("Interfaces") }

	FormCard.FormCard {
		autoSeparators: true

		Repeater {
			model: netctl.interfaces

			// Direct instance (not an inline component declaration): the
			// Repeater default property only receives instances (r8 lesson).
			FormCard.FormTextDelegate {
				required property var modelData

				text: modelData.name + "  ·  " + modelData.state
				description: "IPv4 " + (modelData.ipv4 !== "" ? modelData.ipv4 : "—")
					+ (modelData.ipv6 !== "" ? "   IPv6 " + modelData.ipv6 : "")
					+ (modelData.mac !== "" ? "   " + modelData.mac : "")
			}
		}
	}

	FormCard.FormHeader { title: qsTr("Route / DNS") }

	FormCard.FormCard {
		FormCard.FormTextDelegate {
			text: qsTr("Default route")
			description: netctl.defaultRoute !== ""
				? netctl.defaultRoute
				: qsTr("none")
		}
		FormCard.FormTextDelegate {
			text: qsTr("DNS")
			description: netctl.dns !== "" ? netctl.dns : qsTr("none")
		}
		FormCard.FormTextDelegate {
			text: qsTr("Updated")
			description: netctl.updated
		}
	}

	FormCard.FormCard {
		FormCard.FormButtonDelegate {
			text: qsTr("Refresh now")
			icon.name: "view-refresh"
			onClicked: netctl.refresh()
		}
	}
}
