// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDBusMetaType>
#include <QSocketNotifier>
#include <QClipboard>
#include <linux/genetlink.h>
#include <linux/nfc.h>
#include <sys/socket.h>
#include <unistd.h>
#include <functional>
#include <cstring>

// Read-only observer for the single internal adapter. neard owns RF and all tag I/O.
namespace NfcReader {
using Attributes = QMap<int, QByteArray>;
using Interfaces = QMap<QString, QVariantMap>;
using Objects = QMap<QDBusObjectPath, Interfaces>;

template<typename T> T number(const QByteArray &raw)
{
	T n{};
	if (raw.size() == sizeof n)
		memcpy(&n, raw.constData(), sizeof n);
	return n;
}

inline Attributes parse(const QByteArray &bytes)
{
	Attributes out;
	for (qsizetype pos = 0; pos + NLA_HDRLEN <= bytes.size();) {
		nlattr attr;
		memcpy(&attr, bytes.constData() + pos, sizeof attr);
		if (attr.nla_len < NLA_HDRLEN || attr.nla_len > bytes.size() - pos)
			return {};
		out.insert(attr.nla_type & NLA_TYPE_MASK,
			bytes.mid(pos + NLA_HDRLEN, attr.nla_len - NLA_HDRLEN));
		pos += NLA_ALIGN(attr.nla_len);
	}
	return out;
}

inline QVariantMap identify(const Attributes &a)
{
	const auto mask = number<quint32>(a.value(NFC_ATTR_PROTOCOLS));
	const auto sak = number<quint8>(a.value(NFC_ATTR_TARGET_SEL_RES));
	const auto atqa = number<quint16>(a.value(NFC_ATTR_TARGET_SENS_RES));
	auto uid = a.value(NFC_ATTR_TARGET_NFCID1);
	QString type = "NFC";
	bool classic = false;
	if (mask & NFC_PROTO_MIFARE_MASK) {
		type = "NFC-A / MIFARE";
		if (sak == 0x08 || sak == 0x18 || sak == 0x09) {
			classic = true;
			type = sak == 0x08 ? "MIFARE Classic 1K compatible"
				: sak == 0x18 ? "MIFARE Classic 4K compatible" : "MIFARE Mini compatible";
		} else if (!sak) {
			type = "NFC-A / Type 2 candidate";
		}
	} else if (mask & NFC_PROTO_ISO14443_MASK) {
		type = "ISO-DEP / NFC-A";
	} else if (mask & NFC_PROTO_ISO14443_B_MASK) {
		type = "ISO-DEP / NFC-B";
	} else if (mask & NFC_PROTO_ISO15693_MASK) {
		type = "ISO 15693";
		uid = a.value(NFC_ATTR_TARGET_ISO15693_UID);
	} else if (mask & NFC_PROTO_FELICA_MASK) {
		type = "FeliCa";
	} else if (mask & NFC_PROTO_JEWEL_MASK) {
		type = "NFC Forum Type 1";
	}
	QVariantMap card{{"type", type}, {"classic", classic},
		{"uid", QString::fromLatin1(uid.toHex(':').toUpper())}};
	if (atqa || !a.value(NFC_ATTR_TARGET_NFCID1).isEmpty()) {
		card["atqa"] = QString("%1").arg(atqa, 4, 16, QChar('0')).toUpper();
		card["sak"] = QString("%1").arg(sak, 2, 16, QChar('0')).toUpper();
	}
	return card;
}

inline QStringList records(const Objects &objects, const QString &tag)
{
	QStringList result;
	for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
		if (!it.key().path().startsWith(tag + "/record"))
			continue;
		const auto props = it.value().value("org.neard.Record");
		if (props.isEmpty())
			continue;
		QStringList fields;
		for (auto key : {"Representation", "URI", "AndroidPackage"}) {
			const auto value = props.value(key).toString();
			if (!value.isEmpty())
				fields << value.left(4096);
		}
		const auto mime = props.value("MIME", props.value("MIMEType")).toString().toLower();
		if (mime == "text/vcard" || mime == "text/x-vcard" || mime == "text/plain")
			fields << QString::fromUtf8(props.value("MIMEPayload").toByteArray().left(4096));
		if (fields.isEmpty())
			fields << (mime.isEmpty() ? props.value("Type").toString() : mime);
		result << fields.join('\n');
	}
	return result;
}

// One non-blocking generic netlink socket. Match replies by sequence; never
// treat a cached GET_TARGET dump as a fresh TARGETS_FOUND notification.
class Monitor {
	int fd = -1;
	quint16 family = 0;
	quint32 seq = 0;
	QSocketNotifier *notifier = nullptr;

	bool request(quint16 type, quint8 command, quint16 attr, const char value[4], int flags)
	{
		struct {
			nlmsghdr header;
			genlmsghdr genl;
			nlattr attribute;
			char data[4];
		} msg{};
		msg.header.nlmsg_len = sizeof msg;
		msg.header.nlmsg_type = type;
		msg.header.nlmsg_flags = NLM_F_REQUEST | flags;
		msg.header.nlmsg_seq = ++seq;
		msg.genl.cmd = command;
		msg.genl.version = 1;
		msg.attribute.nla_type = attr;
		msg.attribute.nla_len = NLA_HDRLEN + 4;
		memcpy(msg.data, value, 4);
		return send(fd, &msg, sizeof msg, 0) == sizeof msg;
	}

	void receive()
	{
		alignas(nlmsghdr) char data[16384];
		sockaddr_nl from{};
		socklen_t len = sizeof from;
		int size = recvfrom(fd, data, sizeof data, 0, reinterpret_cast<sockaddr *>(&from), &len);
		if (size < 0 || from.nl_pid != 0)
			return;
		for (auto *h = reinterpret_cast<nlmsghdr *>(data); NLMSG_OK(h, size); h = NLMSG_NEXT(h, size)) {
			if (h->nlmsg_seq && h->nlmsg_seq != seq)
				continue;
			if (h->nlmsg_type == NLMSG_ERROR) {
				error();
				continue;
			}
			if (h->nlmsg_len < NLMSG_HDRLEN + GENL_HDRLEN)
				continue;
			auto *g = static_cast<genlmsghdr *>(NLMSG_DATA(h));
			const auto a = parse(QByteArray(reinterpret_cast<char *>(g) + GENL_HDRLEN,
				h->nlmsg_len - NLMSG_HDRLEN - GENL_HDRLEN));
			if (h->nlmsg_type == GENL_ID_CTRL && !family) {
				family = number<quint16>(a.value(CTRL_ATTR_FAMILY_ID));
				int group = 0;
				for (const auto &raw : parse(a.value(CTRL_ATTR_MCAST_GROUPS))) {
					const auto attrs = parse(raw);
					if (attrs.value(CTRL_ATTR_MCAST_GRP_NAME).startsWith(NFC_GENL_MCAST_EVENT_NAME))
						group = number<int>(attrs.value(CTRL_ATTR_MCAST_GRP_ID));
				}
				if (!family || !group || setsockopt(fd, SOL_NETLINK, NETLINK_ADD_MEMBERSHIP, &group, sizeof group))
					error();
				else if (!request(family, NFC_CMD_GET_DEVICE, NFC_ATTR_DEVICE_INDEX, "\0\0\0", 0))
					error();
			} else if (h->nlmsg_type == family && g->cmd == NFC_CMD_GET_DEVICE) {
				if (number<quint8>(a.value(NFC_ATTR_DEVICE_POWERED)) &&
				    number<quint8>(a.value(NFC_ATTR_RF_MODE)) == NFC_RF_INITIATOR)
					query();
			} else if (h->nlmsg_type == family && g->cmd == NFC_EVENT_TARGETS_FOUND &&
			           number<quint32>(a.value(NFC_ATTR_DEVICE_INDEX)) == 0) {
				query();
			} else if (h->nlmsg_type == family && g->cmd == NFC_CMD_GET_TARGET &&
			           a.contains(NFC_ATTR_TARGET_INDEX) && a.contains(NFC_ATTR_PROTOCOLS)) {
				found(a);
			}
		}
	}

	void query()
	{
		if (!request(family, NFC_CMD_GET_TARGET, NFC_ATTR_DEVICE_INDEX, "\0\0\0", NLM_F_DUMP))
			error();
	}

public:
	std::function<void()> error;
	std::function<void(const Attributes &)> found;
	~Monitor() { stop(); }
	void start()
	{
		fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_GENERIC);
		if (fd < 0 || !request(GENL_ID_CTRL, CTRL_CMD_GETFAMILY, CTRL_ATTR_FAMILY_NAME, NFC_GENL_NAME, 0)) {
			error();
			return;
		}
		notifier = new QSocketNotifier(fd, QSocketNotifier::Read);
		QObject::connect(notifier, &QSocketNotifier::activated, notifier, [this] { receive(); });
	}
	void stop()
	{
		delete notifier;
		notifier = nullptr;
		if (fd >= 0)
			close(fd);
		fd = -1;
		family = 0;
	}
};
}
