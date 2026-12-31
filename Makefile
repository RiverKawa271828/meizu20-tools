# meizu20-tools dev build — mirrors the APKBUILD's build() (pmaports fork)
# ringlight: modular LED engine, one effect = src/eff_<name>.c + one line in
# src/effects.c (dependency-free). ringlight-sensor must NOT glob in (links
# glib/libssc). GUI: Qt6 Quick/Qml + DBus + libssc (raw mag+accel compass)
# + the svqmi QRTR side-channel (plain C, no libqmi: its typed API can't
# express the 48-bit stock event mask — see gui/svqmi.h).
CC ?= gcc
CXX ?= g++
CFLAGS ?= -O2 -Wall
CXXFLAGS ?= -O2 -Wall
PREFIX ?= /usr/local
QT_MOC ?= /usr/lib/qt6/libexec/moc

BIN := ringlight
SRC := $(wildcard src/*.c)
HDR := src/core.h src/effects.h

GUI_BIN := ringlight-gui
GUI_SRC := gui/main.cpp gui/svqmi.c
GUI_QT := $(shell pkg-config --cflags --libs Qt6Quick Qt6Qml Qt6DBus 2>/dev/null)
GUI_LIBS := $(shell pkg-config --cflags --libs libssc 2>/dev/null)

SENSOR_BIN := ringlight-sensor

all: $(BIN)

$(BIN): $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $@ $(SRC)

$(SENSOR_BIN): src/ringlight-sensor.c
	$(CC) $(CFLAGS) -o $@ src/ringlight-sensor.c $$(pkg-config --cflags --libs libssc) -lm

gui: $(GUI_SRC) gui/nfcreader.h gui/morse.h
	$(QT_MOC) gui/main.cpp -o main.moc
	$(CXX) $(CXXFLAGS) -I. $(GUI_SRC) -o $(GUI_BIN) $(GUI_QT) $(GUI_LIBS)

install: $(BIN)
	install -Dm755 $(BIN) $(DESTDIR)$(PREFIX)/bin/$(BIN)

clean:
	rm -f $(BIN) $(SENSOR_BIN) $(GUI_BIN) main.moc

.PHONY: all install clean gui

.PHONY: install-self-check
install-self-check:
	install -Dm755 meizu20-self-check $(DESTDIR)$(PREFIX)/bin/meizu20-self-check
	install -Dm644 meizu20-self-check.service $(DESTDIR)$(PREFIX)/lib/systemd/user/meizu20-self-check.service
	install -Dm644 gui/SelfCheckText.js $(DESTDIR)$(PREFIX)/share/ringlight/SelfCheckText.js
	install -Dm644 gui/SelfCheckView.qml $(DESTDIR)$(PREFIX)/share/ringlight/SelfCheckView.qml
	install -Dm644 gui/SelfCheckPage.qml $(DESTDIR)$(PREFIX)/share/ringlight/SelfCheckPage.qml
	install -Dm644 org.meizu20.tools.self-check.policy $(DESTDIR)$(PREFIX)/share/polkit-1/actions/org.meizu20.tools.self-check.policy
	install -Dm755 meizu20-run-check $(DESTDIR)$(PREFIX)/libexec/meizu20-run-check

# The shared backend is built for this distribution by the device recipe.
.PHONY: install-update-ui
install-update-ui:
	install -Dm644 gui/UpdatePage.qml $(DESTDIR)$(PREFIX)/share/ringlight/UpdatePage.qml
	install -Dm755 update/meizu20-update $(DESTDIR)$(PREFIX)/libexec/meizu20-update
	install -Dm644 update/org.meizu20.tools.update.policy $(DESTDIR)$(PREFIX)/share/polkit-1/actions/org.meizu20.tools.update.policy
