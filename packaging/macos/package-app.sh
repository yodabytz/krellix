#!/bin/bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
build=${KRELLIX_BUILD_DIR:?Set KRELLIX_BUILD_DIR to the tested native Mac build}
qt=${KRELLIX_QT_PREFIX:?Set KRELLIX_QT_PREFIX to the Qt used for that build}
out=${KRELLIX_OUT_DIR:-"$root/dist/packages/macos"}
release=${KRELLIX_MACOS_RELEASE:-1.0.0-rc1}
arch=${KRELLIX_MACOS_ARCH:-$(uname -m)}
case "$arch" in
    x86_64) minimum=${MACOSX_DEPLOYMENT_TARGET:-12.0} ;;
    arm64) minimum=${MACOSX_DEPLOYMENT_TARGET:-15.0} ;;
    *) echo "Unsupported macOS architecture: $arch" >&2; exit 1 ;;
esac
[[ "$arch" == "$(uname -m)" ]] || { echo "Use a native $arch macOS runner." >&2; exit 1; }
[[ "$release" =~ ^[0-9]+\.[0-9]+\.[0-9]+-(rc[0-9]+|[0-9]+(\.[0-9]+){0,2})$ && "$minimum" =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || {
    echo 'Expected a release like 1.0.0-rc1 and a numeric macOS deployment target.' >&2
    exit 1
}
version=${release%%-*}
build_version=${KRELLIX_MACOS_BUILD_NUMBER:-${release#*-}}
if [[ "$build_version" =~ ^rc([0-9]+)$ ]]; then build_version="1.0.${BASH_REMATCH[1]}"; fi
[[ "$build_version" =~ ^[0-9]+(\.[0-9]+){0,2}$ ]]
name="krellix-$release-Darwin-$arch-selfcontained"
for ext in dmg tar.gz sha256; do
    [[ ! -e "$out/$name.$ext" ]] || { echo "Refusing to overwrite $out/$name.$ext" >&2; exit 1; }
done
stage=$(mktemp -d /tmp/krellix-package.XXXXXX)
app="$stage/Krellix.app"
mkdir -p "$app/Contents/"{MacOS,Helpers,Resources/cli,Resources/plugins/krellmoon,PlugIns/krellix} "$out"
cp "$build/bin/krellbt-battery" "$app/Contents/Helpers/"
cp "$build/bin/krellspectrum-coreaudio" "$app/Contents/Helpers/"
cp "$build/bin/krellix" "$app/Contents/MacOS/"
plugins=(krellkam krelldacious krellweather krellwire krellmail krellmoon krellspectrum krellstock krellhealth krellstack krellpkg krellbluetooth krelltop krelltheme)
for plugin in "${plugins[@]}"; do
    cp "$build/plugins/lib$plugin.so" "$app/Contents/PlugIns/krellix/"
done
cp -R "$root/themes" "$app/Contents/Resources/"
bash "$root/packaging/macos/overlay-themes.sh" "$app"
cp "$root/plugins/krellmoon/assets/"*.png "$app/Contents/Resources/plugins/krellmoon/"
cp "$root/packaging/macos/krellix-all" "$app/Contents/Resources/cli/"
chmod 755 "$app/Contents/Resources/cli/krellix-all"
qt_plugins="$qt/share/qt/plugins"
if [[ ! -d "$qt_plugins/platforms" ]]; then
    qt_plugins=$("$qt/bin/qtpaths" --query QT_INSTALL_PLUGINS)
fi
[[ -f "$qt_plugins/platforms/libqcocoa.dylib" && -f "$qt_plugins/platforms/libqoffscreen.dylib" ]]
for category in platforms styles imageformats tls networkinformation; do
    if [[ -d "$qt_plugins/$category" ]]; then
        cp -R "$qt_plugins/$category" "$app/Contents/PlugIns/"
    fi
done
cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>org.cerberix.krellix</string>
<key>CFBundleName</key><string>Krellix</string>
<key>CFBundleExecutable</key><string>krellix</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$build_version</string>
<key>LSMinimumSystemVersion</key><string>$minimum</string>
<key>LSUIElement</key><true/>
<key>NSHighResolutionCapable</key><true/>
<key>NSBluetoothAlwaysUsageDescription</key><string>KrellBT reads battery levels from your connected Bluetooth accessories.</string>
<key>NSBluetoothPeripheralUsageDescription</key><string>KrellBT reads battery levels from your connected Bluetooth accessories.</string>
<key>NSMicrophoneUsageDescription</key><string>KrellSpectrum reads audio from a virtual playback device. It does not use your physical microphone.</string>
</dict></plist>
PLIST
printf '[Paths]\nPlugins = PlugIns\n' > "$app/Contents/Resources/qt.conf"
python3 "$root/packaging/macos/bundle-runtime.py" "$app" "$arch" "$minimum"
addons=()
addon_stage=$(mktemp -d /tmp/krellix-addons.XXXXXX)
trap 'rm -rf -- "$addon_stage"' EXIT
for plugin in "${plugins[@]}"; do
    folder="$addon_stage/$plugin"
    mkdir "$folder"
    module="$folder/lib$plugin.so"
    mv "$app/Contents/PlugIns/krellix/lib$plugin.so" "$module"
    # Standalone modules resolve Qt from the running app, never from Homebrew.
    while IFS= read -r dep; do
        /usr/bin/install_name_tool -change "$dep" "@executable_path/../Frameworks/${dep#@loader_path/../../Frameworks/}" "$module"
    done < <(/usr/bin/otool -arch "$arch" -L "$module" | sed -nE 's/^[[:space:]]*(@loader_path\/\.\.\/\.\.\/Frameworks\/.*) \(compatibility version .*/\1/p')
    case "$plugin" in
        krellmoon) mv "$app/Contents/Resources/plugins/krellmoon" "$folder/" ;;
        krellspectrum) mv "$app/Contents/Helpers/krellspectrum-coreaudio" "$folder/" ;;
        krellbluetooth) mv "$app/Contents/Helpers/krellbt-battery" "$folder/" ;;
    esac
    /usr/bin/codesign --force --sign "${KRELLIX_SIGN_IDENTITY:--}" "$module"
    for helper in "$folder"/krellbt-battery "$folder"/krellspectrum-coreaudio; do
        if [[ -f "$helper" ]]; then /usr/bin/codesign --force --sign "${KRELLIX_SIGN_IDENTITY:--}" "$helper"; fi
    done
    addon="$out/krellix-$plugin-$release-Darwin-$arch.tar.gz"
    [[ ! -e "$addon" ]] || { echo "Refusing to overwrite $addon" >&2; exit 1; }
    COPYFILE_DISABLE=1 tar -czf "$addon" -C "$folder" .
    addons+=("$addon")
done
rmdir "$app/Contents/PlugIns/krellix" "$app/Contents/Resources/plugins" "$app/Contents/Helpers"
/usr/bin/codesign --force --deep --sign "${KRELLIX_SIGN_IDENTITY:--}" "$app"
/usr/bin/codesign --verify --deep --strict "$app"
/usr/bin/osacompile -o "$stage/Krellix All.app" -e 'do shell script "/Applications/Krellix.app/Contents/Resources/cli/krellix-all start"'
/usr/libexec/PlistBuddy -c 'Add :LSUIElement bool true' "$stage/Krellix All.app/Contents/Info.plist"
/usr/bin/codesign --force --deep --sign "${KRELLIX_SIGN_IDENTITY:--}" "$stage/Krellix All.app"
/usr/bin/lipo "$stage/Krellix All.app/Contents/MacOS/applet" -verify_arch "$arch"
cp "$root/packaging/macos/README.txt" "$stage/README.txt"
printf '\nBuild: %s (%s). Requires macOS %s or later.\n' "$release" "$arch" "$minimum" >> "$stage/README.txt"
ln -s /Applications "$stage/Applications"
/usr/bin/hdiutil create -volname "Krellix $release" -srcfolder "$stage" -format UDZO "$out/$name.dmg"
COPYFILE_DISABLE=1 tar -czf "$out/$name.tar.gz" -C "$stage" Krellix.app 'Krellix All.app' README.txt
expected=
if [[ "$release" =~ -rc[0-9]+$ ]]; then expected="$release"; fi
KRELLIX_EXPECTED_VERSION="$expected" bash "$root/packaging/macos/test-package.sh" "$out/$name.tar.gz" "$arch" "${addons[@]}"
(cd "$out" && shasum -a 256 "$name.dmg" "$name.tar.gz" > "$name.sha256")
printf 'Stage: %s\nOutput: %s\n' "$stage" "$out/$name"
