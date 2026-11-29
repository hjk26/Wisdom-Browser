# Wisdom browser: build with `make`, install with `sudo make install` (PREFIX=/usr/local by default).
PREFIX ?= /usr/local
CXX ?= g++
PKGS = gtk4 webkitgtk-6.0 libsecret-1 libsoup-3.0
CXXFLAGS ?= -Os
CXXFLAGS += -std=c++17 -fvisibility=hidden -Wall -Wextra -ffunction-sections -fdata-sections -fno-plt -DNDEBUG $(shell pkg-config --cflags $(PKGS))
LDFLAGS += -Wl,--gc-sections -Wl,-O1 -Wl,--as-needed
LIBS = $(shell pkg-config --libs $(PKGS))
SRC = $(wildcard src/*.cpp)
OBJ = $(SRC:src/%.cpp=build/%.o)

all: wisdom

# One self-contained file for people who just want to run it: launcher + browser inside.
dist: wisdom
	$(CC) -Os -Wall -s -Wl,--as-needed -o build/launcher launcher/launcher.c -ldl
	python3 launcher/pack.py build/launcher wisdom dist-wisdom
	@mkdir -p dist && mv dist-wisdom dist/wisdom-$(shell uname -m)
	@ls -l dist/

build/%.o: src/%.cpp $(wildcard src/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c $< -o $@

wisdom: $(OBJ)
	$(CXX) $(LDFLAGS) -o $@ $(OBJ) $(LIBS)
	strip --strip-unneeded $@

install: wisdom
	install -Dm755 wisdom $(DESTDIR)$(PREFIX)/bin/wisdom
	install -Dm644 data/app.wisdom.Browser.desktop $(DESTDIR)$(PREFIX)/share/applications/app.wisdom.Browser.desktop
	install -Dm644 data/app.wisdom.Browser.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/app.wisdom.Browser.svg
	install -Dm644 data/app.wisdom.Browser.metainfo.xml $(DESTDIR)$(PREFIX)/share/metainfo/app.wisdom.Browser.metainfo.xml
	install -Dm644 man/wisdom.1 $(DESTDIR)$(PREFIX)/share/man/man1/wisdom.1
	-update-desktop-database $(DESTDIR)$(PREFIX)/share/applications 2>/dev/null
	-gtk-update-icon-cache -q $(DESTDIR)$(PREFIX)/share/icons/hicolor 2>/dev/null

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/wisdom $(DESTDIR)$(PREFIX)/share/applications/app.wisdom.Browser.desktop \
	      $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/app.wisdom.Browser.svg

check: build/test_core
	./build/test_core

build/test_core: tests/test_core.cpp src/shield.cpp src/store.cpp $(wildcard src/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -o $@ tests/test_core.cpp src/shield.cpp src/store.cpp $(LIBS)

clean:
	rm -rf build wisdom

.PHONY: all dist check install uninstall clean
