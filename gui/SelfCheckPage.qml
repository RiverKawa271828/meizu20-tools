// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

Kirigami.Page {
    title: checks.pageTitle
    padding: 0
    SelfCheckView {
        id: checks
        anchors.fill: parent
    }
}
