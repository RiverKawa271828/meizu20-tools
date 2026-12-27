// SPDX-License-Identifier: GPL-3.0-or-later
// Build with Qt6Core, Qt6Gui, Qt6DBus and Linux UAPI headers.
#include <QGuiApplication>
#include <QDBusObjectPath>
#include <QVariantMap>
#include "../gui/nfcreader.h"
#include <cassert>

int main()
{
	using namespace NfcReader;
	Attributes a{{NFC_ATTR_PROTOCOLS, QByteArray::fromHex("04000000")},
		{NFC_ATTR_TARGET_NFCID1, QByteArray::fromHex("01234567")},
		{NFC_ATTR_TARGET_SENS_RES, QByteArray::fromHex("0400")},
		{NFC_ATTR_TARGET_SEL_RES, QByteArray::fromHex("08")}};
	auto card = identify(a);
	assert(card["classic"].toBool());
	assert(card["uid"] == "01:23:45:67");
	assert(card["atqa"] == "0004" && card["sak"] == "08");
	a[NFC_ATTR_TARGET_SEL_RES] = QByteArray(1, 0);
	assert(!identify(a)["classic"].toBool());
	assert(parse(QByteArray::fromHex("ff0003000000")).isEmpty());
	assert(parse(QByteArray::fromHex("0500060008000000")).value(6).toHex() == "08");

	const QString path = "/org/neard/nfc0/tag1";
	Objects objects;
	objects[QDBusObjectPath(path + "/record0")]["org.neard.Record"] =
		{{"Type", "Text"}, {"Representation", "<b>hello</b>"}};
	objects[QDBusObjectPath(path + "/record1")]["org.neard.Record"] =
		{{"Type", "URI"}, {"URI", "https://example.org"}};
	objects[QDBusObjectPath(path + "/record2")]["org.neard.Record"] =
		{{"Type", "MIME"}, {"MIME", "text/vcard"}, {"MIMEPayload", QByteArray("FN:Test")}};
	objects[QDBusObjectPath(path + "0/record0")]["org.neard.Record"] =
		{{"Type", "Text"}, {"Representation", "different tag"}};
	assert(records(objects, path) == QStringList({"<b>hello</b>", "https://example.org", "FN:Test"}));
	assert(records(objects, "/org/neard/nfc0/tag2").isEmpty());
}
