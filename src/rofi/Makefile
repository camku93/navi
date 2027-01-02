VERSION = 2.1.2
SHA256 = f5321c8babb2c6cbecd133549f33fbeb62aa3051d8c191d62a2fa748f25d75d7
URL = https://github.com/davatorium/rofi/releases/download/$(VERSION)/rofi-$(VERSION).tar.gz
PREFIX = /usr/local

all: rofi

rofi: scroll.patch
	rm -rf source
	mkdir source
	curl -fsSL -o rofi.tar.gz $(URL)
	echo "$(SHA256)  rofi.tar.gz" | sha256sum -c -
	tar xf rofi.tar.gz -C source --strip-components=1
	patch -d source -p1 < scroll.patch
	meson setup source/build source --prefix=/usr --libdir=lib --buildtype=release -Dcheck=disabled -Dwayland=disabled
	meson compile -C source/build rofi
	cp source/build/rofi rofi
	rm -rf source rofi.tar.gz

clean:
	rm -rf source rofi rofi.tar.gz

install: all
	install -Dm755 rofi $(DESTDIR)$(PREFIX)/lib/navi/rofi

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/lib/navi/rofi
	rmdir $(DESTDIR)$(PREFIX)/lib/navi 2>/dev/null || true

.PHONY: all clean install uninstall
