#!/bin/bash
set -euo pipefail

archive=$1
arch=$2
work=$(mktemp -d)
pid=
cleanup() {
    if [[ -n "$pid" ]]; then
        kill -TERM "$pid" 2>/dev/null || :
        wait "$pid" 2>/dev/null || :
    fi
    if ! rm -rf -- "$work"; then
        printf 'Warning: could not remove smoke-test directory %s\n' "$work" >&2
    fi
}
trap cleanup EXIT

tar -xzf "$archive" -C "$work"
app="$work/Krellix.app"
host="$app/Contents/MacOS/krellix"
[[ "$(uname -m)" == "$arch" ]]
/usr/bin/lipo "$host" -verify_arch "$arch"
/usr/bin/codesign --verify --deep --strict "$app"
/usr/bin/codesign --verify --deep --strict "$work/Krellix All.app"
mkdir -p "$work/home/.config" "$work/home/.local/share"
mkdir -p "$work/home/.config/krellix"
printf '%s\n' '[plugins]' 'krellweather\enabled=false' 'krellwire\enabled=false' \
    'krellpkg\enabled=false' 'krellpkg\systems\brew=false' 'krellhealth\enabled=false' \
    'krellstack\enabled=false' 'krelltop\enabled=false' 'krellmail\enabled=false' \
    'krellkam\enabled=false' 'krelldacious\enabled=false' 'krellspectrum\enabled=false' \
    'krellbluetooth\enabled=false' 'krellmoon\enabled=false' 'krellwifi\enabled=false' \
    'krellstock\quotes_enabled=false' 'krellstock\ticker_enabled=false' \
    > "$work/home/.config/krellix/krellix-package-check.ini"
clean_env=(
    env -i "HOME=$work/home" "CFFIXED_USER_HOME=$work/home"
    "XDG_CONFIG_HOME=$work/home/.config" "XDG_DATA_HOME=$work/home/.local/share"
    PATH=/usr/bin:/bin:/usr/sbin:/sbin LANG=en_US.UTF-8
    HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ANALYTICS=1
    QT_QPA_PLATFORM=offscreen QT_LOGGING_RULES=krellix.plugin.info=true
)
cd "$work"
"${clean_env[@]}" "$host" --version
plugin_count=$(find "$app/Contents/PlugIns/krellix" -type f -name '*.so' | wc -l | tr -d ' ')
"${clean_env[@]}" "$host" --instance package-check --monitors host,cpu,mem,proc > "$work/smoke.log" 2>&1 &
pid=$!
for ((n = 0; n < 20; ++n)); do
    count=$(grep -c 'factory ready' "$work/smoke.log" || :)
    if ! kill -0 "$pid" 2>/dev/null; then cat "$work/smoke.log" >&2; exit 1; fi
    if [[ "$count" -eq "$plugin_count" ]]; then break; fi
    sleep 1
done
sleep 2
if [[ "$plugin_count" -lt 1 || "$count" -ne "$plugin_count" ]] || ! kill -0 "$pid" 2>/dev/null; then
    cat "$work/smoke.log" >&2
    exit 1
fi
printf 'Extracted %s package launched and loaded all %s bundled Krellix plugins.\n' "$arch" "$plugin_count"
