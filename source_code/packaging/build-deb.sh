#!/usr/bin/env bash
# Builds an installable Debian package (.deb) of Pardus PowerTracker.
#
#   cd source_code
#   ./packaging/build-deb.sh            -> pardus-powertracker_<version>_<arch>.deb
#
# Install it with:   sudo apt install ./pardus-powertracker_*.deb
# Remove it with:    sudo apt remove pardus-powertracker
#
# Steps: compile with meson (prefix /usr) -> install into a staging folder
# (DESTDIR) -> write DEBIAN/control + maintainer scripts -> dpkg-deb --build.
set -euo pipefail

cd "$(dirname "$0")/.."          # source_code/
SRC_DIR="$(pwd)"
BUILD_DIR="$SRC_DIR/build-deb"
STAGE_DIR="$BUILD_DIR/pkgroot"

PACKAGE="pardus-powertracker"
VERSION="$(grep -m1 "version" meson.build | sed -E "s/.*'([0-9.]+)'.*/\1/")"
ARCH="$(dpkg --print-architecture)"
OUTPUT="$SRC_DIR/${PACKAGE}_${VERSION}_${ARCH}.deb"

echo ">> Derleniyor (sürüm $VERSION, mimari $ARCH)"
rm -rf "$BUILD_DIR"
meson setup "$BUILD_DIR" --prefix=/usr --buildtype=release -Dbuild_gui=true >/dev/null
meson compile -C "$BUILD_DIR"

echo ">> Paket klasörüne kuruluyor"
DESTDIR="$STAGE_DIR" meson install -C "$BUILD_DIR" --no-rebuild >/dev/null
strip --strip-unneeded "$STAGE_DIR/usr/bin/power-tracker-daemon" "$STAGE_DIR/usr/bin/power-tracker-gui"

# ---- dependencies: ask dpkg-shlibdeps which packages provide the libraries
# our two programs link against (Qt6, SQLite, libsystemd...)
echo ">> Bağımlılıklar bulunuyor"
SHLIB_DIR="$BUILD_DIR/shlibs"
mkdir -p "$SHLIB_DIR/debian"
printf 'Source: %s\n\nPackage: %s\nArchitecture: any\n' "$PACKAGE" "$PACKAGE" > "$SHLIB_DIR/debian/control"
LIB_DEPENDS="$(cd "$SHLIB_DIR" && dpkg-shlibdeps -O --ignore-missing-info \
    "$STAGE_DIR/usr/bin/power-tracker-daemon" "$STAGE_DIR/usr/bin/power-tracker-gui" 2>/dev/null \
    | sed -n 's/^shlibs:Depends=//p')" || true
if [ -z "$LIB_DEPENDS" ]; then
  echo "   (dpkg-shlibdeps çalışmadı, varsayılan liste kullanılıyor)"
  LIB_DEPENDS="libqt6widgets6, libqt6dbus6, libqt6gui6, libqt6core6t64 | libqt6core6, libsqlite3-0, libsystemd0, libstdc++6, libc6"
fi
DEPENDS="$LIB_DEPENDS, dbus, systemd"
INSTALLED_KB="$(du -sk "$STAGE_DIR/usr" | cut -f1)"

# ---- package metadata
mkdir -p "$STAGE_DIR/DEBIAN"
cat > "$STAGE_DIR/DEBIAN/control" <<EOF
Package: $PACKAGE
Version: $VERSION
Section: utils
Priority: optional
Architecture: $ARCH
Depends: $DEPENDS
Installed-Size: $INSTALLED_KB
Maintainer: Muhammed Mustafa Tekin, Hamza Boyraz
Homepage: https://github.com/HamzaBoyraz/power-tracker-app
Description: Per-application power and battery monitor for Pardus
 Pardus PowerTracker measures how much CPU power every process and
 application uses (Intel/AMD RAPL or an estimation model), shows the
 battery usage per application since the last unplug, the battery
 health, and lets the user freeze, resume or lower the priority of
 processes. Applications can be restricted while on battery
 (nice + cgroup v2 CPU limit). A root daemon collects the data and a
 Qt6 tray application shows it over D-Bus.
EOF

# after installing: start the service, refresh D-Bus rules, menu and icons
cat > "$STAGE_DIR/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if [ "$1" = "configure" ]; then
  systemctl daemon-reload || true
  systemctl reload dbus || true
  systemctl enable power-tracker-daemon.service || true
  systemctl restart power-tracker-daemon.service || true
  command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
  command -v update-desktop-database >/dev/null && update-desktop-database -q /usr/share/applications || true
fi
exit 0
EOF

# before removing: stop the service (it also undoes battery restrictions)
cat > "$STAGE_DIR/DEBIAN/prerm" <<'EOF'
#!/bin/sh
set -e
if [ "$1" = "remove" ] || [ "$1" = "purge" ]; then
  systemctl disable --now power-tracker-daemon.service || true
fi
exit 0
EOF

# after removing: reload systemd; "purge" also deletes the collected data
cat > "$STAGE_DIR/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
systemctl daemon-reload || true
if [ "$1" = "purge" ]; then
  rm -rf /var/lib/powertracker
fi
exit 0
EOF
chmod 0755 "$STAGE_DIR/DEBIAN/postinst" "$STAGE_DIR/DEBIAN/prerm" "$STAGE_DIR/DEBIAN/postrm"

echo ">> Paket oluşturuluyor"
dpkg-deb --root-owner-group --build "$STAGE_DIR" "$OUTPUT" >/dev/null
echo
echo "Hazır: $OUTPUT"
echo "Kurmak için:   sudo apt install ./$(basename "$OUTPUT")"
echo "İçeriği gör:   dpkg -c $(basename "$OUTPUT")"
