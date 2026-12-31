/* SPDX-License-Identifier: GPL-3.0-or-later */
/* main.cpp — Meizu20-Tools GUI shell: loads the QML UI and applies modes.
 * Arm and Lights-off are password-gated through `pkexec led-helper`
 * (polkit action org.meizu20.tools.led-control, auth_admin: prompts EVERY
 * time — user round 136 wants symmetric confirmation to avoid accidental
 * taps; systemd's manage-unit-files action can't be scoped per-unit, the
 * journal showed it both denied and password-prompting inconsistently).
 * The UI state only updates after the password succeeds, so every press
 * has visible feedback. Row-click preview stays password-free: transient
 * 10s, no state change (its unit restart is allowed by 50-ringlight.rules
 * for active local sessions). Armed state = unit enabled + mode file.
 *
 * GNSS/compass backend (r20) — no new privileged surface:
 *  - GPS switch: ModemManager Location.Setup over the system bus. Its
 *    polkit action org.freedesktop.ModemManager1.Location defaults to
 *    allow_active=yes, so the active session toggles it with no prompt —
 *    only the GPS bits move, 3GPP cell-id info is left alone.
 *  - Position: ModemManager's own Location property (gps-nmea entry),
 *    parsed here (GGA). NOT geoclue: this modem rejects the AGPS bits that
 *    geoclue asks for in the same Setup call ("Failed to receive operation
 *    mode indication"), so geoclue can never enable GPS itself, and Qt's
 *    geoclue2 plugin additionally failed with UnknownSourceError on this
 *    build. Reading MM's NMEA is the same data geoclue would read, with one
 *    moving part fewer — and we own the switch anyway.
 *  - Compass: our own heading from the raw MMC56x3x magnetometer plus the
 *    accelerometer (tilt-compensated). The SSC rotation vector was measured
 *    to be ~69 deg off on this port while the raw field matched reference
 *    phones, so the fused vector is NOT used. No IIO driver, no DT node,
 *    no iio-sensor-proxy patch.
 */
/* libssc/glib FIRST and inside extern "C": the libssc headers have no own
 * extern "C" guards (C++ would mangle ssc_sensor_compass_* and fail to
 * link), and glib's gdbusintrospection.h has a struct member literally
 * named "signals" which Qt's `signals` macro (Q_SIGNALS) would mangle if
 * the Qt headers were parsed first — include order is load bearing. */
extern "C" {
#include <libssc-sensor.h>
#include <libssc-sensor-accelerometer.h>
#include <libssc-sensor-magnetometer.h>
}
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QUrl>
#include <QProcess>
#include <QDateTime>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QSettings>
#include <QTime>
#include <QObject>
#include <QTimer>
#include <QElapsedTimer>
#include <QSet>
#include <QEventLoop>
#include <QNetworkInterface>
#include <QAbstractSocket>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>

static const QString MODE_PATH = QStringLiteral("/var/lib/ringlight/mode");
static const QString SENSOR_PATH = QStringLiteral("/var/lib/ringlight/sensor");
static const QString UNIT = QStringLiteral("ringlight-boot.service");
static const QString HELPER = QStringLiteral("/usr/lib/ringlight/led-helper");

static bool write_mode(const QString &mode) {
	QDir().mkpath(QStringLiteral("/var/lib/ringlight"));
	QFile f(MODE_PATH);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
		return false;
	f.write((mode + QStringLiteral("\n")).toUtf8());
	return f.error() == QFileDevice::NoError;
}

class RingCtl : public QObject {
	Q_OBJECT
	Q_PROPERTY(QString bootMode MEMBER m_bootMode NOTIFY bootModeChanged)
	Q_PROPERTY(bool sensorOn MEMBER m_sensorOn NOTIFY sensorOnChanged)
	Q_PROPERTY(bool busy MEMBER m_pending NOTIFY busyChanged)
	Q_PROPERTY(QString statusError MEMBER m_statusError NOTIFY statusErrorChanged)
public:
	using QObject::QObject;
	QString bootMode() const { return m_bootMode; }
	bool sensorOn() const { return m_sensorOn; }
	Q_INVOKABLE QString currentMode() const {
		QFile f(MODE_PATH);
		if (!f.open(QIODevice::ReadOnly))
			return QStringLiteral("off");
		QString s = QString::fromUtf8(f.readAll()).trimmed();
		return s.isEmpty() ? QStringLiteral("off") : s;
	}
	bool readSensor() const {
		QFile f(SENSOR_PATH);
		if (!f.open(QIODevice::ReadOnly))
			return false;
		return QString::fromUtf8(f.readAll()).trimmed() == QStringLiteral("on");
	}
	/* armed = unit enabled + file mode; anything else reads as "off" (the
	 * helper keeps the mode file on master-off since round 139, so this is
	 * purely unit state). QML calls this at startup, so no ringctl method
	 * runs at QML-load time (the old load-time binding threw TypeError:
	 * of null). Emits unconditionally: if any load-time binding was
	 * disturbed, this re-evaluates every checked binding on completion. */
	Q_INVOKABLE void refresh() {
		QProcess p;
		p.start(QStringLiteral("systemctl"), { QStringLiteral("is-enabled"), UNIT });
		p.waitForFinished(2000);
		QString state = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
		m_bootMode = (state == QStringLiteral("enabled"))
			? currentMode() : QStringLiteral("off");
		m_sensorOn = readSensor();
		setStatusError(QString());
		emit bootModeChanged();
		emit sensorOnChanged();
	}
	/* password-gated: arm the boot animation (enable + restart = plays now) */
	Q_INVOKABLE void select(const QString &mode) {
		run_helper({ QStringLiteral("arm"), mode }, [this, mode] {
			m_bootMode = mode;
			emit bootModeChanged();
		});
	}
	/* password-gated: master off (disable + stop both units, stays dark
	 * across boots; the mode file survives — re-arm via a mode switch) */
	Q_INVOKABLE void lightsOff() {
		run_helper({ QStringLiteral("off") }, [this] {
			m_bootMode = QStringLiteral("off");
			emit bootModeChanged();
		});
	}
	/* shake-trigger switch: NO privilege involved — the file is
	 * user-writable (tmpfiles), it only gates reaction to shakes */
	Q_INVOKABLE void sensorSet(bool on) {
		QDir().mkpath(QStringLiteral("/var/lib/ringlight"));
		QFile f(SENSOR_PATH);
		if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
			return;
		f.write((on ? QStringLiteral("on\n") : QStringLiteral("off\n")).toUtf8());
		if (f.error() == QFileDevice::NoError) {
			m_sensorOn = on;
			emit sensorOnChanged();
		}
	}
	Q_INVOKABLE void preview(const QString &mode) { /* 10s try, no state change */
		QString keep = currentMode(); /* preserve the FILE, not bootMode —
		 * master-off state must not clobber the armed-mode memory */
		if (!write_mode(mode))
			return;
		QProcess::startDetached(QStringLiteral("systemctl"),
			{ QStringLiteral("restart"), UNIT });
		QTimer::singleShot(11000, [keep] { write_mode(keep); });
	}
signals:
	void bootModeChanged();
	void sensorOnChanged();
	void busyChanged();
	void statusErrorChanged();

private:
	void setStatusError(const QString &err) {
		if (m_statusError == err)
			return;
		m_statusError = err;
		emit statusErrorChanged();
	}
	void run_helper(const QStringList &args, const std::function<void()> &onOk) {
		if (m_pending) /* one dialog at a time */
			return;
		m_pending = true;
		emit busyChanged();
		setStatusError(QString());
		auto *p = new QProcess(this);
		connect(p, &QProcess::errorOccurred, this,
			[this, p](QProcess::ProcessError) {
				if (!m_pending)
					return;
				m_pending = false;
				emit busyChanged();
				setStatusError(tr("Failed to run pkexec: %1").arg(p->errorString()));
				p->deleteLater();
			});
		connect(p, &QProcess::finished, this,
			[this, p, onOk](int rc, QProcess::ExitStatus st) {
				m_pending = false;
				emit busyChanged();
				const QString errText =
					QString::fromUtf8(p->readAllStandardError()).trimmed();
				p->deleteLater();
				/* cancel / auth failure leaves the UI untouched; rc=126 is
				 * pkexec's explicit user-dismissal code (not an error). */
				if (st == QProcess::NormalExit && rc == 0) {
					onOk();
				} else if (st != QProcess::NormalExit || rc != 126) {
					setStatusError(errText.isEmpty()
						? tr("Helper failed (exit %1)").arg(rc)
						: errText.section(QLatin1Char('\n'), 0, 0));
				}
			});
		p->start(QStringLiteral("pkexec"), QStringList() << HELPER << args);
	}
	bool m_pending = false;
	QString m_bootMode = QStringLiteral("off");
	bool m_sensorOn = false;
	QString m_statusError;
};

/* ---------------------------------------------------------------------- */
/* GNSS/compass backend                                                    */
/* ---------------------------------------------------------------------- */

static const QString MM_SERVICE = QStringLiteral("org.freedesktop.ModemManager1");
static const QString MM_LOCATION_IFACE =
	QStringLiteral("org.freedesktop.ModemManager1.Modem.Location");
/* ModemManager MMModemLocationSource bits */
static const uint MM_SRC_3GPP = 1u << 0;
static const uint MM_SRC_GPS_RAW = 1u << 1;
static const uint MM_SRC_GPS_NMEA = 1u << 2;

/* NMEA GGA fields: 0=id 1=time 2=lat 3=N/S 4=lon 5=E/W 6=quality
 * 7=sats 8=hdop 9=altitude(M) — quality 0 = no fix (indoors: satellite
 * signals are blocked, not a bug; XTRA helps with ephemeris only). */
struct NmeaFix {
	bool valid = false;
	double lat = 0.0;
	double lon = 0.0;
	double alt = 0.0;
	double hdop = 0.0;
	int sats = -1;
	QString constellations;
};

static double nmea_deg(const QString &val, const QString &hemi) {
	bool ok = false;
	const double v = val.toDouble(&ok);
	if (!ok)
		return 0.0;
	const int deg = int(v / 100.0);
	const double min = v - deg * 100.0;
	double d = deg + min / 60.0;
	if (hemi == QLatin1String("S") || hemi == QLatin1String("W"))
		d = -d;
	return d;
}

static NmeaFix parse_nmea(const QString &nmea) {
	NmeaFix fix;
	static const QRegularExpression sep(QStringLiteral("\r\n|\n|\r"));
	const QStringList lines = nmea.split(sep, Qt::SkipEmptyParts);
	QString fixTime, svTime;
	QStringList parts;
	int total = 0;
	for (const QString &line : lines) {
		if (!line.startsWith(QLatin1Char('$')))
			continue;
		const QStringList f = line.mid(1).split(QLatin1Char(','));
		// MM caches each sentence independently and may return them in either order.
		if (f.at(0) == QLatin1String("PNURA") && f.size() == 10) {
			const QStringList names = {QStringLiteral("GPS"), QStringLiteral("GLONASS"),
				QStringLiteral("北斗"), QStringLiteral("Galileo"), QStringLiteral("QZSS"),
				QStringLiteral("SBAS"), QStringLiteral("NavIC"), QStringLiteral("Other")};
			svTime = f.at(1);
			parts.clear();
			total = 0;
			for (int i = 0; i < names.size(); ++i) {
				bool ok = false;
				int n = f.at(i + 2).section(QLatin1Char('*'), 0, 0).toInt(&ok);
				if (!ok || n < 0 || n > 99) {
					svTime.clear();
					break;
				}
				total += n;
				if (n)
					parts << QStringLiteral("%1 %2").arg(names.at(i)).arg(n);
			}
			continue;
		}
		if (f.size() < 10 || !f.at(0).endsWith(QLatin1String("GGA")))
			continue;
		if (f.at(6).toInt() <= 0) { /* 0 = no fix */
			fix = NmeaFix();
			continue;
		}
		fixTime = f.at(1);
		fix.valid = true;
		fix.lat = nmea_deg(f.at(2), f.at(3));
		fix.lon = nmea_deg(f.at(4), f.at(5));
		bool haveCount = false;
		const int count = f.at(7).toInt(&haveCount);
		fix.sats = haveCount && count >= 0 && count <= 99 ? count : -1;
		fix.hdop = f.at(8).toDouble();
		fix.alt = f.at(9).toDouble();
	}
	if (fix.valid && !svTime.isEmpty() && svTime == fixTime && total == fix.sats)
		fix.constellations = parts.join(QStringLiteral(" · "));
	return fix;
}

/* Compass: raw magnetometer + accelerometer, both at 25 Hz. libssc is GLib
 * based and its sync helpers iterate the GLOBAL default main context, so a
 * worker thread deadlocks inside the synchronous open (r20 first attempt:
 * "worker start" then silence). Instead this runs on the GUI thread and an
 * 8ms QTimer pumps g_main_context_iteration(nullptr, FALSE) while the page
 * is open — the classic Qt/GLib bridge, and the only consumer of that
 * context in the process. Opening is retried every 3s because the SSC
 * session can lag (early boot / sensorspd restarts). */
class GnssCtl : public QObject {
	Q_OBJECT
	Q_PROPERTY(bool gpsOn MEMBER m_gpsOn NOTIFY gpsOnChanged)
	Q_PROPERTY(bool compassReady MEMBER m_compassReady NOTIFY compassReadyChanged)
	Q_PROPERTY(double heading MEMBER m_heading NOTIFY headingChanged)
	Q_PROPERTY(double rawHeading MEMBER m_rawHeading NOTIFY headingChanged)
	Q_PROPERTY(double headingVel MEMBER m_headingVel NOTIFY headingChanged)
	Q_PROPERTY(double pitch MEMBER m_pitch NOTIFY tiltChanged)
	Q_PROPERTY(double roll MEMBER m_roll NOTIFY tiltChanged)
	Q_PROPERTY(QString notice MEMBER m_notice NOTIFY noticeChanged)
	Q_PROPERTY(bool fix MEMBER m_fix NOTIFY posChanged)
	Q_PROPERTY(double lat MEMBER m_lat NOTIFY posChanged)
	Q_PROPERTY(double lon MEMBER m_lon NOTIFY posChanged)
	Q_PROPERTY(double alt MEMBER m_alt NOTIFY posChanged)
	Q_PROPERTY(double hdop MEMBER m_hdop NOTIFY posChanged)
	Q_PROPERTY(int sats MEMBER m_sats NOTIFY posChanged)
	Q_PROPERTY(QString updated MEMBER m_updated NOTIFY posChanged)
	Q_PROPERTY(QString constellations MEMBER m_constellations NOTIFY posChanged)
public:
	using QObject::QObject;
	~GnssCtl() override {
		stopCompass();
	}
	/* called once from main(): load the persisted switch (default on) */
	void load_pref() {
		QSettings s;
		m_gpsOn = s.value(QStringLiteral("gps/enabled"), true).toBool();
		emit gpsOnChanged();
	}
	/* page opened: assert the GPS state against ModemManager in BOTH
	 * directions (geoclue cannot do it — see the file header), start the
	 * compass and the NMEA poller; page closed: release everything. */
	Q_INVOKABLE void pageOpened() {
		startCompass();
		m_modemPath = modemPath();
		applyGps(m_gpsOn);
		if (!m_poll) {
			m_poll = new QTimer(this);
			m_poll->setInterval(1000);
			connect(m_poll, &QTimer::timeout, this, &GnssCtl::pollPosition);
		}
		m_poll->start();
		pollPosition();
	}
	Q_INVOKABLE void pageClosed() {
		stopCompass();
		if (m_poll)
			m_poll->stop();
		clearFix();
		/* r51: the engine follows the switch, not the page lifecycle —
		 * the old applyGps(false) here forced a cold engine restart on
		 * every page reopen (minutes of empty sky-wait at a marginal
		 * window: "the page almost never shows data", measured
		 * 2026-12-07). Turning GPS off is the switch's job. */
	}
	Q_INVOKABLE void setGps(bool on) {
		m_gpsOn = on;
		QSettings s;
		s.setValue(QStringLiteral("gps/enabled"), on);
		emit gpsOnChanged();
		applyGps(on);
		if (!on)
			clearFix();
		pollPosition();
	}
signals:
	void gpsOnChanged();
	void compassReadyChanged();
	void headingChanged();
	void tiltChanged();
	void noticeChanged();
	void posChanged();

private:
	void setNotice(const QString &text) {
		if (m_notice == text)
			return;
		m_notice = text;
		emit noticeChanged();
	}
	void clearFix() {
		if (!m_fix && m_lat == 0.0 && m_lon == 0.0)
			return;
		m_fix = false;
		m_lat = m_lon = m_alt = m_hdop = 0.0;
		m_sats = -1;
		m_constellations.clear();
		m_updated.clear();
		emit posChanged();
	}
	/* this ModemManager build has no Manager.GetDevices (1.25.95 temp
	 * patch set), so probe the standard object numbering instead */
	static QString modemPath() {
		QDBusConnection bus = QDBusConnection::systemBus();
		for (int i = 0; i < 4; i++) {
			const QString path =
				QStringLiteral("/org/freedesktop/ModemManager1/Modem/%1").arg(i);
			QDBusInterface props(MM_SERVICE, path,
				QStringLiteral("org.freedesktop.DBus.Properties"), bus);
			QDBusReply<QDBusVariant> r = props.call(QStringLiteral("Get"),
				MM_LOCATION_IFACE, QStringLiteral("Enabled"));
			if (r.isValid())
				return path;
		}
		return QString();
	}
	/* move only the GPS bits: 3GPP (cell-id) location stays as it was */
	void applyGps(bool on) {
		if (m_modemPath.isEmpty())
			m_modemPath = modemPath();
		if (m_modemPath.isEmpty()) {
			setNotice(tr("No modem found"));
			return;
		}
		QDBusConnection bus = QDBusConnection::systemBus();
		QDBusInterface props(MM_SERVICE, m_modemPath,
			QStringLiteral("org.freedesktop.DBus.Properties"), bus);
		QDBusReply<QDBusVariant> cur = props.call(QStringLiteral("Get"),
			MM_LOCATION_IFACE, QStringLiteral("Enabled"));
		uint mask = cur.isValid() ? cur.value().variant().toUInt() : MM_SRC_3GPP;
		const uint gpsBits = MM_SRC_GPS_RAW | MM_SRC_GPS_NMEA;
		const uint want = on ? (mask | gpsBits) : (mask & ~gpsBits);
		if (want == mask && on) {
			setNotice(tr("GPS on — a fix needs a view of the sky"));
			return;
		}
		QDBusInterface loc(MM_SERVICE, m_modemPath, MM_LOCATION_IFACE, bus);
		QDBusMessage r = loc.call(QStringLiteral("Setup"), want, want != 0);
		if (r.type() == QDBusMessage::ErrorMessage) {
			setNotice(tr("GPS switch failed: %1").arg(r.errorMessage()));
			return;
		}
		if (on) {
			/* r51 anti-recurrence pin: MM's GPS refresh once sat at
			 * 30 s against this page's 12 s staleness window — the
			 * fix "flashed and vanished" in 12/18 s cycles until a
			 * reboot reset it (measured 2026-12-07: healthy cadence
			 * is 5 s). Pin the rate every switch-on; best-effort,
			 * engines without the method just error silently. */
			QDBusMessage rr = loc.call(
				QStringLiteral("SetGpsRefreshRate"), 5u);
			if (rr.type() == QDBusMessage::ErrorMessage)
				qWarning() << "gnss: SetGpsRefreshRate:"
					   << rr.errorMessage();
		}
		setNotice(on ? tr("GPS on — a fix needs a view of the sky")
			     : tr("GPS off (cell-id location untouched)"));
	}
	/* pull the gps-nmea entry out of MM's Location dictionary (a{uv});
	 * r48: ASYNC — the old synchronous Get ran on the GUI thread every
	 * second and could stall the compass render for the length of a
	 * bus round trip. GPS now never blocks the compass refresh loop. */
	void pollPosition() {
		if (!m_gpsOn) {
			clearFix();
			return;
		}
		if (m_modemPath.isEmpty())
			m_modemPath = modemPath();
		if (m_nmeaPending || m_modemPath.isEmpty())
			return;
		/* MM keeps the LAST NMEA in the property even after the engine
		 * stops producing (e.g. the last outdoor fix), so a fix only
		 * counts while the sentence is still changing: every live GGA
		 * carries a fresh time field. Measured cadence on this engine:
		 * the property advances every ~6 s (r47, three UTC samples),
		 * so the stale window must exceed two update periods — the old
		 * 3 s window killed a live fix half the time ("fix flashes and
		 * vanishes", first outdoor test 2026-12-06). 12 s still catches
		 * a dead engine (frozen sentence) within one page poll cycle
		 * past its second missed update. */
		QDBusMessage msg = QDBusMessage::createMethodCall(MM_SERVICE,
			m_modemPath,
			QStringLiteral("org.freedesktop.DBus.Properties"),
			QStringLiteral("Get"));
		msg << MM_LOCATION_IFACE << QStringLiteral("Location");
		m_nmeaPending = true;
		QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(
			QDBusConnection::systemBus().asyncCall(msg), this);
		connect(w, &QDBusPendingCallWatcher::finished, this,
			[this, w](QDBusPendingCallWatcher *self) {
			m_nmeaPending = false;
			QDBusPendingReply<QDBusVariant> reply = *self;
			self->deleteLater();
			if (!reply.isValid()) {
				qWarning() << "gnss-dbg: Get FAILED:"
					   << reply.error().message();
				return;
			}
			handleNmea(reply.value().variant());
		});
	}
	void handleNmea(const QVariant &v) {
		QString nmea;
		if (v.canConvert<QDBusArgument>()) {
			const QDBusArgument arg = v.value<QDBusArgument>();
			arg.beginMap();
			while (!arg.atEnd()) {
				uint key = 0;
				QDBusVariant val;
				arg.beginMapEntry();
				arg >> key >> val;
				arg.endMapEntry();
				if (key == MM_SRC_GPS_NMEA)
					nmea = val.variant().toString();
			}
			arg.endMap();
		}
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		if (nmea != m_lastNmea) {
			m_lastNmea = nmea;
			m_lastNmeaChangeMs = now;
		}
	const bool fresh = !nmea.isEmpty() && (now - m_lastNmeaChangeMs) < 12000;
	const NmeaFix fix = fresh ? parse_nmea(nmea) : NmeaFix();
	if (!fix.valid) {
		clearFix();
		return;
	}
		m_fix = true;
		m_lat = fix.lat;
		m_lon = fix.lon;
		m_alt = fix.alt;
		m_hdop = fix.hdop;
		m_sats = fix.sats;
		m_constellations = fix.constellations;
		m_updated = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
		emit posChanged();
	}
	/* angular velocity estimate (deg/s) between raw sensor samples: the
	 * render loop uses it as a feed-forward so the dial keeps moving at the
	 * real rate between samples instead of easing-and-stalling on each one
	 * (that "breathing" was the fast-rotation stutter) */
	static void track_velocity(GnssCtl *ctl, double h) {
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		if (ctl->m_lastSampleMs > 0) {
			const double dt = (now - ctl->m_lastSampleMs) / 1000.0;
			if (dt > 0.005 && dt < 0.4) {
				const double inst = angle_diff(h, ctl->m_lastHeading) / dt;
				ctl->m_headingVel = 0.65 * ctl->m_headingVel + 0.35 * inst;
			}
		}
		ctl->m_lastSampleMs = now;
		ctl->m_lastHeading = h;
	}
	/* angular velocity estimate (deg/s) between raw sensor samples: the
	 * render loop uses it as a feed-forward so the dial keeps turning at
	 * the real rate between samples instead of easing-and-stalling on each
	 * one (that "breathing" was the fast-rotation stutter) */
	static double angle_diff(double a, double b) {
		double d = std::fmod(a - b, 360.0);
		if (d > 180.0)
			d -= 360.0;
		if (d < -180.0)
			d += 360.0;
		return d;
	}
	static double angle_norm(double a) {
		a = std::fmod(a, 360.0);
		return a < 0.0 ? a + 360.0 : a;
	}
	/* ---- compass: our own, from raw magnetometer + accelerometer ------
	 * Measured 2026-12-01 (phone flat): raw-MMC56x3x tilt-compensated
	 * heading 93.6 deg vs the ADSP rotation-vector azimuth 24.5 deg, while
	 * two reference phones read 85 / 91 on the same heading — so the SSC
	 * rotation vector is the wrong source on this port (its magnetometer
	 * calibration does not take effect) and the raw magnetometer is right.
	 * Heading = atan2(-Bh.x, Bh.y), Bh = B projected onto the plane
	 * perpendicular to measured gravity (flat screen-up accel = (0,0,+9.8)
	 * on this device; that formula matched the reference phones). */
	static void compute_heading(GnssCtl *ctl) {
		const double an = sqrt(ctl->m_ax * ctl->m_ax + ctl->m_ay * ctl->m_ay
			+ ctl->m_az * ctl->m_az);
		if (an < 1.0)
			return; /* free fall / bad accel sample */
		const double gx = ctl->m_ax / an, gy = ctl->m_ay / an,
			gz = ctl->m_az / an;
		const double dot = ctl->m_mx * gx + ctl->m_my * gy + ctl->m_mz * gz;
		const double bx = ctl->m_mx - dot * gx;
		const double by = ctl->m_my - dot * gy;
		if (fabs(bx) < 1e-3 && fabs(by) < 1e-3)
			return;
		const double h = angle_norm(atan2(-bx, by) * 180.0 / M_PI);
		track_velocity(ctl, h);
		if (!ctl->m_haveHeading) {
			ctl->m_rawHeading = h;
			ctl->m_haveHeading = true;
		} else {
			/* 25 Hz stream: light low-pass is enough, the render loop
			 * covers the rest */
			ctl->m_rawHeading = angle_norm(ctl->m_rawHeading
				+ 0.35 * angle_diff(h, ctl->m_rawHeading));
		}
		ctl->m_heading = ctl->m_rawHeading;
		emit ctl->headingChanged();
	}
	static void on_mag_sample(SSCSensorMagnetometer *self, gfloat x, gfloat y,
		gfloat z, gpointer user_data) {
		(void) self;
		auto *ctl = static_cast<GnssCtl *>(user_data);
		ctl->m_mx = x;
		ctl->m_my = y;
		ctl->m_mz = z;
		ctl->m_haveMag = true;
		if (ctl->m_haveAccel)
			compute_heading(ctl);
	}
	static void on_acc_sample(SSCSensorAccelerometer *self, gfloat x, gfloat y,
		gfloat z, gpointer user_data) {
		(void) self;
		auto *ctl = static_cast<GnssCtl *>(user_data);
		ctl->m_ax = x;
		ctl->m_ay = y;
		ctl->m_az = z;
		ctl->m_haveAccel = true;
		/* tilt for the two spirit levels: roll = left/right lean,
		 * pitch = front/back lean; flat screen-up (0,0,+9.8) gives 0/0 */
		const double horiz = sqrt(ctl->m_ax * ctl->m_ax + ctl->m_az * ctl->m_az);
		ctl->m_roll = atan2(ctl->m_ax, ctl->m_az) * 180.0 / M_PI;
		ctl->m_pitch = atan2(-ctl->m_ay, horiz) * 180.0 / M_PI;
		emit ctl->tiltChanged();

		if (ctl->m_haveMag)
			compute_heading(ctl);
	}
	void tryOpenCompass() {
		if (m_ready)
			return;
		g_autoptr(GError) err = nullptr;
		m_magSensor = ssc_sensor_magnetometer_new_sync(nullptr, &err);
		if (!m_magSensor) {
			g_message("compass: no magnetometer: %s",
				err ? err->message : "?");
			g_clear_error(&err);
			return;
		}
		g_clear_error(&err);
		m_accelSensor = ssc_sensor_accelerometer_new_sync(nullptr, &err);
		if (!m_accelSensor) {
			g_message("compass: no accelerometer: %s",
				err ? err->message : "?");
			g_object_unref(m_magSensor);
			m_magSensor = nullptr;
			g_clear_error(&err);
			return;
		}
		g_clear_error(&err);
		g_signal_connect(m_magSensor, "measurement",
			G_CALLBACK(&GnssCtl::on_mag_sample), this);
		g_signal_connect(m_accelSensor, "measurement",
			G_CALLBACK(&GnssCtl::on_acc_sample), this);
		if (!ssc_sensor_magnetometer_open_sync(m_magSensor, nullptr, &err)
			|| !ssc_sensor_accelerometer_open_sync(m_accelSensor, nullptr,
				&err)) {
			g_message("compass: open failed: %s",
				err ? err->message : "?");
			g_clear_error(&err);
			return;
		}
		if (m_retry)
			m_retry->stop();
		g_message("compass: ready (mag+accel)");
		m_ready = true;
		m_compassReady = true;
		emit compassReadyChanged();
	}
	void startCompass() {
		if (m_pump)
			return;
		m_compassReady = false;
		emit compassReadyChanged();
		m_pump = new QTimer(this);
		m_pump->setInterval(8);
		connect(m_pump, &QTimer::timeout, this, [] {
			g_main_context_iteration(nullptr, FALSE);
		});
		m_pump->start();
		m_retry = new QTimer(this);
		m_retry->setInterval(3000);
		connect(m_retry, &QTimer::timeout, this, &GnssCtl::tryOpenCompass);
		m_retry->start();
		tryOpenCompass();
	}
	void stopCompass() {
		if (m_retry) {
			m_retry->stop();
			m_retry->deleteLater();
			m_retry = nullptr;
		}
		if (m_accelSensor) {
			ssc_sensor_accelerometer_close_sync(m_accelSensor, nullptr, nullptr);
			g_object_unref(m_accelSensor);
			m_accelSensor = nullptr;
		}
		if (m_magSensor) {
			ssc_sensor_magnetometer_close_sync(m_magSensor, nullptr, nullptr);
			g_object_unref(m_magSensor);
			m_magSensor = nullptr;
		}
		if (m_pump) {
			m_pump->stop();
			m_pump->deleteLater();
			m_pump = nullptr;
		}
		if (m_compassReady) {
			m_compassReady = false;
			emit compassReadyChanged();
		}
		m_haveHeading = false;
		m_haveMag = false;
		m_haveAccel = false;
		m_ready = false;
		m_headingVel = 0.0;
		m_lastSampleMs = 0;
	}

	bool m_gpsOn = true;
	bool m_compassReady = false;
	double m_heading = 0.0;      /* smoothed, offset applied */
	double m_rawHeading = 0.0;   /* smoothed tilt-compensated heading */
	double m_headingVel = 0.0;   /* deg/s, low-passed */
	double m_pitch = 0.0, m_roll = 0.0;  /* deg, from accel (spirit levels) */
	qint64 m_lastSampleMs = 0;
	double m_lastHeading = 0.0;
	bool m_haveHeading = false;
	bool m_haveMag = false;
	bool m_haveAccel = false;
	bool m_ready = false;
	double m_mx = 0.0, m_my = 0.0, m_mz = 0.0;   /* last field, uT */
	double m_ax = 0.0, m_ay = 0.0, m_az = 0.0;   /* last gravity, m/s2 */
	SSCSensorMagnetometer *m_magSensor = nullptr;
	SSCSensorAccelerometer *m_accelSensor = nullptr;
	QString m_notice;
	bool m_fix = false;
	double m_lat = 0.0;
	double m_lon = 0.0;
	double m_alt = 0.0;
	double m_hdop = 0.0;
	int m_sats = -1;
	QString m_updated;
	QString m_modemPath;
	QString m_lastNmea;
	bool m_nmeaPending = false;
	qint64 m_lastNmeaChangeMs = 0;
	QTimer *m_poll = nullptr;
	QTimer *m_pump = nullptr;      /* GLib context pump */
	QTimer *m_retry = nullptr;     /* SSC open retry */
	QString m_constellations;
};

/* Poll only while a network view is visible. During Wi-Fi resume even an
 * ip link query may block on RTNL. Bound the entire asynchronous snapshot
 * and never queue a second child while the first is still exiting. */
static void stopChildOnExit(QProcess &child, QObject *owner)
{
	// QProcess may emit finished() from its destructor after the owner's
	// result buffers are gone. Disconnect before destroying any members.
	QObject::disconnect(&child, nullptr, owner, nullptr);
	if (child.state() != QProcess::NotRunning) {
		child.kill();
		child.waitForFinished(1000);
	}
}

class NetCtl : public QObject {
	Q_OBJECT
	Q_PROPERTY(QVariantList interfaces MEMBER m_interfaces NOTIFY changed)
	Q_PROPERTY(QString defaultRoute MEMBER m_defaultRoute NOTIFY changed)
	Q_PROPERTY(QString dns MEMBER m_dns NOTIFY changed)
	Q_PROPERTY(QString updated MEMBER m_updated NOTIFY changed)
public:
	~NetCtl() override { stopChildOnExit(query, this); }

	explicit NetCtl(QObject *parent = nullptr) : QObject(parent) {
		retry.setSingleShot(true);
		timeout.setSingleShot(true);
		connect(&retry, &QTimer::timeout, this, &NetCtl::refresh);
		connect(&timeout, &QTimer::timeout, this, [this] {
			cancelled = true;
			query.kill();
		});
		connect(&query, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
			if (error == QProcess::FailedToStart) complete(false);
		});
		connect(&query, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
			if (cancelled || code != 0 || status != QProcess::NormalExit) {
				complete(false);
				return;
			}
			output[step] = query.readAllStandardOutput();
			if (++step < commands.size()) {
				query.start("ip", commands.at(step));
				return;
			}
			publish(output[0], output[1], output[2]);
			complete(true);
		});
	}

	Q_INVOKABLE void watch(QObject *page, bool visible) {
		if (visible) {
			if (pages.contains(page)) return;
			pages.insert(page);
			if (pages.size() == 1) refresh();
		} else {
			pages.remove(page);
			if (!pages.isEmpty()) return;
			retry.stop();
			if (pending) {
				cancelled = true;
				query.kill();
			}
		}
	}

	Q_INVOKABLE void refresh() {
		if (pending || pages.isEmpty()) return;
		retry.stop();
		pending = true;
		cancelled = false;
		step = 0;
		timeout.start(3000);
		query.start("ip", commands.first());
	}
signals:
	void finished(bool success);

private:
	void complete(bool success) {
		timeout.stop();
		pending = false;
		if (!pages.isEmpty()) {
			if (!success) {
				m_updated = tr("Unavailable · last successful update: %1").arg(lastSuccess);
				emit changed();
			}
			retry.start(2000);
		}
		emit finished(success);
	}

	void publish(const QByteArray &addrOut, const QByteArray &linkOut, const QByteArray &routeOut) {
		QMap<QString, QVariantMap> byName;
		QStringList order;
		auto ensure = [&](const QString &name) {
			if (!byName.contains(name)) {
				QVariantMap m;
				m.insert(QStringLiteral("name"), name);
				m.insert(QStringLiteral("state"), QString());
				m.insert(QStringLiteral("ipv4"), QString());
				m.insert(QStringLiteral("ipv6"), QString());
				m.insert(QStringLiteral("mac"), QString());
				byName.insert(name, m);
				order << name;
			}
			return byName.value(name);
		};

		const QRegularExpression linkRe(QStringLiteral(
			"^\\d+:\\s+([^:]+):\\s+<([^>]*)>.*?state\\s+(\\S+)"));
		const QRegularExpression macRe(QStringLiteral("link/ether\\s+([0-9a-fA-F:]{17})"));
		for (const QByteArray &line : linkOut.split('\n')) {
			const QString l = QString::fromLatin1(line);
			const QRegularExpressionMatch m = linkRe.match(l);
			if (!m.hasMatch())
				continue;
			QString name = m.captured(1).trimmed();
			/* "qmapmux0.0@rmnet_ipa0" -> "qmapmux0.0" (addr lines use the
			 * bare name). */
			if (name.contains('@'))
				name = name.left(name.indexOf('@'));
			if (m.captured(2).contains(QStringLiteral("LOOPBACK")))
				continue;
			QString st = m.captured(3);
			if (st == QStringLiteral("UNKNOWN")
			    && m.captured(2).contains(QStringLiteral("UP")))
				st = QStringLiteral("up");
			QVariantMap e = ensure(name);
			e.insert(QStringLiteral("state"), st);
			const QString mac = macRe.match(l).captured(1);
			if (!mac.isEmpty())
				e.insert(QStringLiteral("mac"), mac);
			byName[name] = e;
		}

		const QRegularExpression addrRe(QStringLiteral(
			"^\\d+:\\s+(\\S+)\\s+(inet6?)\\s+(\\S+)/(\\d+)(.*)$"));
		const QRegularExpression scopeRe(QStringLiteral("scope\\s+(\\S+)"));
		for (const QByteArray &line : addrOut.split('\n')) {
			const QString l = QString::fromLatin1(line);
			const QRegularExpressionMatch m = addrRe.match(l);
			if (!m.hasMatch())
				continue;
			const QString name = m.captured(1);
			if (name == QStringLiteral("lo"))
				continue;
			const QString fam = m.captured(2);
			const QString addr = m.captured(3) + "/" + m.captured(4);
			const QString scope = scopeRe.match(m.captured(5)).captured(1);
			QVariantMap e = ensure(name);
			if (fam == QStringLiteral("inet")
			    && e.value(QStringLiteral("ipv4")).toString().isEmpty())
				e.insert(QStringLiteral("ipv4"), addr);
			else if (fam == QStringLiteral("inet6")
				 && scope == QStringLiteral("global")
				 && e.value(QStringLiteral("ipv6")).toString().isEmpty())
				e.insert(QStringLiteral("ipv6"), addr);
			byName[name] = e;
		}

		QVariantList list;
		for (const QString &name : order) {
			QVariantMap e = byName.value(name);
			if (e.value(QStringLiteral("ipv4")).toString().isEmpty()
			    && e.value(QStringLiteral("ipv6")).toString().isEmpty())
				continue;
			list.append(e);
		}
		std::sort(list.begin(), list.end(),
			  [](const QVariant &a, const QVariant &b) {
				  const QString an = a.toMap().value(QStringLiteral("name")).toString();
				  const QString bn = b.toMap().value(QStringLiteral("name")).toString();
				  auto rank = [](const QString &n) {
					  if (n.startsWith(QStringLiteral("wl"))) return 0;
					  if (n.startsWith(QStringLiteral("usb"))) return 1;
					  if (n.startsWith(QStringLiteral("qmapmux"))
					      || n.startsWith(QStringLiteral("rmnet"))
					      || n.startsWith(QStringLiteral("wwan"))) return 2;
					  return 3;
				  };
				  const int ar = rank(an), br = rank(bn);
				  return ar != br ? ar < br : an < bn;
			  });

		m_defaultRoute = QString::fromLatin1(routeOut).trimmed();

		QStringList dns;
		QFile rr(QStringLiteral("/etc/resolv.conf"));
		if (rr.open(QIODevice::ReadOnly)) {
			const QList<QByteArray> lines = rr.readAll().split('\n');
			for (const QByteArray &line : lines) {
				const QByteArray t = line.trimmed();
				if (t.startsWith("nameserver ")) {
					dns << QString::fromLatin1(t.mid(11)).trimmed();
					if (dns.size() >= 3)
						break;
				}
			}
		}
		m_dns = dns.join(QStringLiteral(", "));
		m_updated = lastSuccess = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
		m_interfaces = list;
		emit changed();
	}

signals:
	void changed();

private:
	QVariantList m_interfaces;
	QString m_defaultRoute;
	QString m_dns;
	QString m_updated;
	QString lastSuccess = QStringLiteral("—");
	QSet<QObject *> pages;
	QTimer retry, timeout;
	QProcess query;
	bool pending = false, cancelled = false;
	qsizetype step = 0;
	QByteArray output[3];
	const QList<QStringList> commands = {
		{"-o", "addr", "show"}, {"-o", "link", "show"}, {"-4", "route", "show", "default"}
	};
};

#include "morse.h"
#include <linux/lirc.h>
#include <sys/ioctl.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

class FingerprintCtl : public QObject {
	Q_OBJECT
public:
	FingerprintCtl() {
		connect(&toggle, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
			emit toggleFinished(status == QProcess::NormalExit && code == 0);
		});
		connect(&toggle, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
			if (error == QProcess::FailedToStart) emit toggleFinished(false);
		});
		connect(&proc, &QProcess::readyReadStandardOutput, this, &FingerprintCtl::readLines);
		connect(&proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
			readLines();
			bool ok = status == QProcess::NormalExit && code == 0;
			if (listing)
				emit listed(ok && deviceFound && !listFailed, fingers);
			else
				emit finished(ok && completed);
		});
		connect(&proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
			if (error != QProcess::FailedToStart) return;
			if (listing) emit listed(false, {});
			else emit finished(false);
		});
	}
	~FingerprintCtl() override {
		cancel();
		if (proc.state() != QProcess::NotRunning) proc.waitForFinished(1500);
	}
	Q_INVOKABLE bool unlockEnabled() const {
		QFile denied("/etc/security/meizu20-fingerprint-disabled");
		if (!denied.exists()) return true;
		if (!denied.open(QIODevice::ReadOnly)) return false;
		return !denied.readAll().split('\n').contains(qgetenv("USER"));
	}
	Q_INVOKABLE void setUnlockEnabled(bool enabled) {
		if (toggle.state() != QProcess::NotRunning) return;
		toggle.start("/usr/bin/pkexec", {"/usr/libexec/meizu20-fingerprint",
			enabled ? QStringLiteral("enable") : QStringLiteral("disable")});
	}
	Q_INVOKABLE void refresh() {
		if (proc.state() != QProcess::NotRunning) return;
		listing = true;
		deviceFound = false;
		listFailed = false;
		fingers.clear();
		auto env = QProcessEnvironment::systemEnvironment();
		env.insert("LC_ALL", "C");
		proc.setProcessEnvironment(env);
		proc.setProcessChannelMode(QProcess::MergedChannels);
		proc.start("/usr/bin/fprintd-list", {qEnvironmentVariable("USER")});
	}
	Q_INVOKABLE void enroll(const QString &finger) {
		if (proc.state() != QProcess::NotRunning) return;
		listing = false;
		completed = false;
		proc.setProcessEnvironment(QProcessEnvironment::systemEnvironment());
		proc.setProcessChannelMode(QProcess::SeparateChannels);
		proc.start("/usr/bin/pkexec", {"/usr/libexec/meizu20-fingerprint", "enroll", finger});
	}
	Q_INVOKABLE void cancel() {
		// EOF asks the Marathon helper to close both the TA and fprintd sessions.
		if (!listing) proc.closeWriteChannel();
	}
signals:
	void toggleFinished(bool success);
	void listed(bool ok, const QStringList &fingers);
	void result(const QString &line);
	void finished(bool success);
private:
	void readLines() {
		while (proc.canReadLine()) {
			const auto line = QString::fromUtf8(proc.readLine()).trimmed();
			if (listing) {
				if (line.startsWith("Using device ")) deviceFound = true;
				if (line.contains("failed:")) listFailed = true;
				if (line.startsWith("- #")) fingers << line.section(": ", -1);
			} else {
				if (line == "enroll-completed") completed = true;
				emit result(line);
			}
		}
	}
	QProcess toggle;
	QProcess proc;
	bool listing = true;
	bool deviceFound = false;
	bool listFailed = false;
	bool completed = false;
	QStringList fingers;
};

class InfraredCtl : public QObject {
	Q_OBJECT
	Q_PROPERTY(bool sending READ sending NOTIFY changed)
	Q_PROPERTY(QString status READ status NOTIFY changed)
	Q_PROPERTY(int progress READ progress NOTIFY changed)
public:
	InfraredCtl() {
		timer.setTimerType(Qt::PreciseTimer);
		timer.setSingleShot(true);
		connect(&timer, &QTimer::timeout, this, &InfraredCtl::step);
		connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
			[this](Qt::ApplicationState state) {
				if (state != Qt::ApplicationActive) stop();
			});
	}
	~InfraredCtl() override { stop(); }
	bool sending() const { return fd >= 0; }
	QString status() const { return message; }
	int progress() const { return percent; }
	Q_INVOKABLE QString preview(const QString &input) const {
		return QString::fromStdString(Morse::encode(input.toStdString()).preview);
	}
	Q_INVOKABLE void stop() {
		if (sending()) finish(tr("Stopped"));
	}
	Q_INVOKABLE void send(const QString &input) {
		if (sending()) return;
		percent = 0;
		units = Morse::encode(input.toStdString()).units;
		if (units.empty() || input.size() > 64)
			return finish(tr("Check the message."));
		// Only open the onboard transmitter, even if a USB receiver is present.
		fd = ::open("/dev/meizu-ir", O_WRONLY | O_CLOEXEC);
		if (fd < 0)
			return finish(errno == ENOENT ? tr("Infrared transmitter unavailable. Check the kernel and device rules.")
				: tr("Cannot open transmitter: %1").arg(qt_error_string(errno)));
		if (::flock(fd, LOCK_EX | LOCK_NB) < 0)
			return finish(tr("Transmitter busy."));
		unsigned int features = 0, hz = 38000;
		if (::ioctl(fd, LIRC_GET_FEATURES, &features) < 0 ||
		    !(features & LIRC_CAN_SEND_PULSE) ||
		    ::ioctl(fd, LIRC_SET_SEND_CARRIER, &hz) < 0)
			return finish(tr("38 kHz transmission unavailable."));
		message = tr("Sending…");
		clock.start();
		step();
	}
signals:
	void changed();
private:
	void finish(const QString &text) {
		timer.stop();
		if (fd >= 0) ::close(fd);
		fd = -1;
		message = text;
		emit changed();
	}
	void step() {
		// A 100 ms dot contains five 4 ms bursts. Schedule against monotonic
		// time so a late wakeup never causes a train of catch-up writes.
		const int ms = int(clock.elapsed());
		const int total = int(units.size()) * 100;
		if (ms >= total) {
			percent = 100;
			return finish(tr("Transmission complete"));
		}
		if (units[ms / 100] == '1') {
			const unsigned int pulse = 4000;
			if (::write(fd, &pulse, sizeof(pulse)) != sizeof(pulse))
				return finish(tr("Transmission failed: %1").arg(qt_error_string(errno)));
		}
		percent = ms * 100 / total;
		timer.start(qMax(10, (ms / 20 + 1) * 20 - int(clock.elapsed())));
		emit changed();
	}
	QTimer timer;
	QElapsedTimer clock;
	std::string units;
	QString message;
	int fd = -1, percent = 0;
};

#include "nfcreader.h"

class NfcCtl : public QObject {
	Q_OBJECT
	Q_PROPERTY(QVariantMap card READ card NOTIFY changed)
	Q_PROPERTY(QStringList records READ records NOTIFY changed)
	Q_PROPERTY(bool failed READ failed NOTIFY changed)

public:
	NfcCtl() {
		qDBusRegisterMetaType<NfcReader::Interfaces>();
		qDBusRegisterMetaType<NfcReader::Objects>();
		monitor.error = [this] { m_failed = true; emit changed(); };
		monitor.found = [this](const NfcReader::Attributes &a) {
			++generation;
			m_failed = false;
			tag = QString("/org/neard/nfc0/tag%1").arg(
				NfcReader::number<quint32>(a.value(NFC_ATTR_TARGET_INDEX)));
			m_card = NfcReader::identify(a);
			m_records.clear();
			emit changed();
			readRecords();
		};
	}

	QVariantMap card() const { return m_card; }
	QStringList records() const { return m_records; }
	bool failed() const { return m_failed; }

	Q_INVOKABLE void observe(bool on) {
		if (active == on)
			return;
		active = on;
		auto bus = QDBusConnection::systemBus();
		if (on) {
			bus.connect("org.neard", "/", "org.freedesktop.DBus.ObjectManager",
				"InterfacesAdded", this, SLOT(readRecords()));
			monitor.start();
		} else {
			bus.disconnect("org.neard", "/", "org.freedesktop.DBus.ObjectManager",
				"InterfacesAdded", this, SLOT(readRecords()));
			monitor.stop();
			++generation;
			tag.clear();
			m_card.clear();
			m_records.clear();
			m_failed = false;
			emit changed();
		}
	}

	Q_INVOKABLE void copyUid() {
		const QString uid = m_card.value("uid").toString();
		if (!uid.isEmpty())
			QGuiApplication::clipboard()->setText(uid);
	}

signals:
	void changed();

private slots:
	void readRecords() {
		if (!active || tag.isEmpty())
			return;
		const auto msg = QDBusMessage::createMethodCall("org.neard", "/",
			"org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
		auto *watcher = new QDBusPendingCallWatcher(
			QDBusConnection::systemBus().asyncCall(msg, 2000), this);
		connect(watcher, &QDBusPendingCallWatcher::finished, this,
			[this, id = generation](QDBusPendingCallWatcher *w) {
				QDBusPendingReply<NfcReader::Objects> reply = *w;
				w->deleteLater();
				if (id != generation || reply.isError())
					return;
				const auto lines = NfcReader::records(reply.value(), tag);
				if (!lines.isEmpty() && lines != m_records) {
					m_records = lines;
					emit changed();
				}
			});
	}

private:
	NfcReader::Monitor monitor;
	QVariantMap m_card;
	QStringList m_records;
	QString tag;
	quint64 generation = 0;
	bool active = false;
	bool m_failed = false;
};

#include <QClipboard>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTimer>

class NuraUpdater : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString output READ output NOTIFY changed)
    Q_PROPERTY(QString offer READ offer NOTIFY changed)
    QProcess proc;
    QStringDecoder decode{QStringDecoder::Utf8};
    QString log, next, token, directory, action;
    bool active = false;
    void readOutput() {
        log += decode(proc.readAll());
        emit changed();
    }
public:
    NuraUpdater() {
        proc.setProcessChannelMode(QProcess::MergedChannels);
        connect(&proc, &QProcess::readyRead, this, &NuraUpdater::readOutput);
        connect(&proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                active = false;
                log = proc.errorString();
                emit changed();
            }
        });
        connect(&proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            readOutput();
            active = false;
            if (code == 0 && status == QProcess::NormalExit && action == "check") {
                auto m = QRegularExpression("(?m)^KERNEL=([a-f0-9]{64})$").match(log);
                if (m.hasMatch()) {
                    token = m.captured(1);
                    next = "kernel-upgrade";
                    log.remove(m.capturedStart(), m.capturedLength());
                }
            } else if (code != 0 || status != QProcess::NormalExit) {
                log += QStringLiteral("\n操作未完成，请查询状态。");
            }
            emit changed();
        });
    }
    bool busy() const { return active; }
    QString output() const { return log; }
    QString offer() const { return next; }
    Q_INVOKABLE void run(QString verb, QUrl folder) {
        if (active) return;
        QStringList args{"/usr/libexec/meizu20-update", verb};
        if (verb == "check") {
            if (!folder.isLocalFile()) return;
            directory = folder.toLocalFile();
            args << directory;
        } else if (verb == "kernel-upgrade") {
            if (next != verb || folder.toLocalFile() != directory || token.isEmpty()) return;
            args << directory << "--checked" << token;
        }
        decode.resetState();
        action = verb;
        token.clear();
        next.clear();
        log.clear();
        active = true;
        emit changed();
        proc.start("/usr/bin/pkexec", args);
    }
signals:
    void changed();
};

class SelfCheck : public QObject {
	Q_OBJECT
	Q_PROPERTY(bool busy READ busy NOTIFY changed)
	Q_PROPERTY(QVariantMap report READ report NOTIFY changed)
	Q_PROPERTY(bool needsAuth READ needsAuth CONSTANT)
	Q_PROPERTY(bool authorizing MEMBER verifying NOTIFY changed)
	Q_PROPERTY(bool authorizationFailed MEMBER authFailed NOTIFY changed)
public:
	~SelfCheck() override { stopChildOnExit(process, this); }
	SelfCheck() {
		m_report = readReport();
		if (m_report.value("state") == "running")
			m_report.clear();
		connect(&poll, &QTimer::timeout, this, [this] {
			const auto current = readReport();
			if (current.value("run").toString() != previous && current.value("state") == "running") {
				m_report = current;
				emit changed();
			}
		});
		connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
			// CLI exit 1/2 mean a valid failed/incomplete report.
			finish(status == QProcess::NormalExit &&
			       (code == 0 || (needsAuth() && (code == 1 || code == 2))));
		});
		connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
			if (error == QProcess::FailedToStart)
				finish(false);
		});
		deadline.setSingleShot(true);
		connect(&deadline, &QTimer::timeout, &process, &QProcess::kill);
	}
	bool busy() const { return running; }
	QVariantMap report() const { return m_report; }
	bool needsAuth() const {
#ifdef MARATHON_TOOLBOX
		return false;
#else
		return true;
#endif
	}
	Q_INVOKABLE void start() {
		if (running) return;
		authFailed = false;
		previous = readReport().value("run").toString();
		m_report.clear();
		running = true;
		if (needsAuth()) {
			verifying = true;
			QFile::remove(reportPath());
			emit changed();
			deadline.start(120000);
			process.start("/usr/bin/pkexec", {"/usr/libexec/meizu20-run-check"});
			return;
		}
		emit changed();
		poll.start(300);
		deadline.start(40000);
		process.start("systemctl", {"--user", "start", "meizu20-self-check.service"});
	}
	Q_INVOKABLE void copySummary(const QString &summary) {
		if (!running && !m_report.value("rows").toList().isEmpty())
			QGuiApplication::clipboard()->setText(summary);
	}
signals:
	void changed();
private:
	QString reportPath() const {
		return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
			+ "/meizu20-self-check.json";
	}
	QVariantMap readReport() const {
		QFile file(reportPath());
		if (!file.open(QIODevice::ReadOnly)) return {};
		return parseReport(file.read(65536));
	}
	QVariantMap parseReport(const QByteArray &bytes) const {
		QFile boot("/proc/sys/kernel/random/boot_id");
		if (!boot.open(QIODevice::ReadOnly)) return {};
		auto data = QJsonDocument::fromJson(bytes).object();
		if (data.value("schema").toInt() != 4
		    || data.value("run").toString().isEmpty()
		    || data.value("boot").toString() != QString::fromLatin1(boot.readAll().trimmed())) return {};
		return data.toVariantMap();
	}
	void storeReport(const QVariantMap &current) {
		QSaveFile file(reportPath());
		const auto bytes = QJsonDocument::fromVariant(current).toJson(QJsonDocument::Compact);
		if (file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
		    && file.write(bytes) == bytes.size() && file.commit())
			m_report = current;
		else
			authFailed = true;
		emit changed();
	}
	void finish(bool ok) {
		if (needsAuth()) {
			deadline.stop();
			running = verifying = false;
			const auto result = parseReport(process.readAllStandardOutput());
			if (ok && result.value("run").toString() != previous
			    && !result.value("rows").toList().isEmpty()
			    && QStringList{"pass", "unknown", "fail"}.contains(result.value("state").toString())) {
				storeReport(result);
			} else {
				authFailed = true;
				emit changed();
			}
			return;
		}
		poll.stop();
		deadline.stop();
		running = false;
		m_report = readReport();
		if (!ok || m_report.value("run").toString() == previous
		    || m_report.value("rows").toList().isEmpty()
		    || !QStringList{"pass", "unknown", "fail"}.contains(m_report.value("state").toString()))
			m_report = {{"state", "error"}};
		emit changed();
	}
	QTimer poll, deadline;
	QProcess process;
	QString previous;
	QVariantMap m_report;
	bool running = false;
	bool verifying = false, authFailed = false;
};

int main(int argc, char **argv) {
	QGuiApplication app(argc, argv);
	/* Headless diagnostic for the Network page: prints exactly what NetCtl
	 * would hand to QML (interfaces + route + DNS) and exits. */
	if (argc > 1 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--dump-net")) {
		NetCtl n;
		QEventLoop loop;
		bool success = false;
		QObject::connect(&n, &NetCtl::finished, &loop, [&](bool result) {
			success = result;
			loop.quit();
		});
		QTimer::singleShot(0, &n, [&] { n.watch(&n, true); });
		loop.exec();
		if (!success) return 1;
		const QVariantList l = n.property("interfaces").toList();
		fprintf(stderr, "NetCtl dump: %d interfaces\n", (int)l.size());
		for (const QVariant &v : l) {
			const QVariantMap m = v.toMap();
			fprintf(stderr, "  %s [%s] ipv4=%s ipv6=%s mac=%s\n",
				qPrintable(m.value(QStringLiteral("name")).toString()),
				qPrintable(m.value(QStringLiteral("state")).toString()),
				qPrintable(m.value(QStringLiteral("ipv4")).toString()),
				qPrintable(m.value(QStringLiteral("ipv6")).toString()),
				qPrintable(m.value(QStringLiteral("mac")).toString()));
		}
		fprintf(stderr, "route=%s\ndns=%s\n",
			qPrintable(n.property("defaultRoute").toString()),
			qPrintable(n.property("dns").toString()));
		return 0;
	}
	QCoreApplication::setOrganizationName(QStringLiteral("meizu20"));
	QCoreApplication::setApplicationName(QStringLiteral("meizu20-tools"));
	QGuiApplication::setDesktopFileName(QStringLiteral("meizu20-tools"));

	/* Dual-frontend QML resolution:
	 *  - Single-frontend packages (Plasma or Marathon) install their chosen
	 *    QML tree directly into /usr/share/ringlight/Main.qml.
	 *  - Side-by-side or dev runs can install both under kirigami/ and
	 *    marathon/, selected automatically via XDG_CURRENT_DESKTOP or
	 *    explicitly with --ui <kirigami|marathon> / --qml <path>. */
	QString qmlPath;
	QString uiArg;
	for (int i = 1; i < argc; ++i) {
		const QString a = QString::fromLocal8Bit(argv[i]);
		if (a == QStringLiteral("--qml") && i + 1 < argc) {
			qmlPath = QString::fromLocal8Bit(argv[++i]);
		} else if (a == QStringLiteral("--ui") && i + 1 < argc) {
			uiArg = QString::fromLocal8Bit(argv[++i]).toLower();
		}
	}
	if (qmlPath.isEmpty()) {
		const QString base = QStringLiteral("/usr/share/ringlight");
		const QString marathonQml = base + QStringLiteral("/marathon/Main.qml");
		const QString kirigamiQml = base + QStringLiteral("/kirigami/Main.qml");
		const QString defaultQml = base + QStringLiteral("/Main.qml");
		const bool isMarathon = qEnvironmentVariable("XDG_CURRENT_DESKTOP")
			.contains(QStringLiteral("marathon"), Qt::CaseInsensitive);
		if (uiArg == QStringLiteral("marathon") && QFile::exists(marathonQml))
			qmlPath = marathonQml;
		else if (uiArg == QStringLiteral("kirigami") && QFile::exists(kirigamiQml))
			qmlPath = kirigamiQml;
		else if (isMarathon && QFile::exists(marathonQml))
			qmlPath = marathonQml;
		else if (QFile::exists(defaultQml))
			qmlPath = defaultQml;
		else if (QFile::exists(marathonQml))
			qmlPath = marathonQml;
		else
			qmlPath = defaultQml;
	}

	NfcCtl nfc;
	InfraredCtl infrared;
	FingerprintCtl fingerprint;
	NuraUpdater updater;
	SelfCheck selfCheck;
	RingCtl ctl;
	GnssCtl gnss;
	NetCtl net;
	// Destroy pages before their context objects, including inactive stack entries.
	QQmlApplicationEngine engine;
	ctl.refresh();
	gnss.load_pref();
	engine.rootContext()->setContextProperty(QStringLiteral("ringctl"), &ctl);
	engine.rootContext()->setContextProperty(QStringLiteral("gnssctl"), &gnss);
	engine.rootContext()->setContextProperty(QStringLiteral("netctl"), &net);
	engine.rootContext()->setContextProperty(QStringLiteral("nfcctl"), &nfc);
	engine.rootContext()->setContextProperty(QStringLiteral("infrared"), &infrared);
	engine.rootContext()->setContextProperty(QStringLiteral("fingerprint"), &fingerprint);
	engine.rootContext()->setContextProperty(QStringLiteral("nuraUpdate"), &updater);
	engine.rootContext()->setContextProperty(QStringLiteral("selfCheck"), &selfCheck);
	engine.load(QUrl::fromLocalFile(qmlPath));
	if (engine.rootObjects().isEmpty())
		return 1;
	return app.exec();
}
#include "main.moc"
