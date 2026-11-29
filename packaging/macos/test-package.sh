#!/bin/bash
set -euo pipefail

archive=$1
arch=$2
shift 2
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
version=$("${clean_env[@]}" "$host" --version)
printf '%s\n' "$version"
if [[ -n "${KRELLIX_EXPECTED_VERSION:-}" ]]; then [[ "$version" == "Krellix $KRELLIX_EXPECTED_VERSION" ]]; fi
[[ ! -e "$app/Contents/PlugIns/krellix" && ! -e "$app/Contents/Resources/plugins" && ! -e "$app/Contents/Helpers" ]]
launch() {
    local expected=$1 count=0 n
    "${clean_env[@]}" "$host" --instance package-check --monitors host,cpu,mem,proc > "$work/smoke.log" 2>&1 &
    pid=$!
    for ((n = 0; n < 20; ++n)); do
        if ! kill -0 "$pid" 2>/dev/null; then cat "$work/smoke.log" >&2; return 1; fi
        count=$(grep -c 'factory ready' "$work/smoke.log" || :)
        if [[ "$count" -eq "$expected" ]]; then break; fi
        sleep 1
    done
    sleep 2
    count=$(grep -c 'factory ready' "$work/smoke.log" || :)
    if [[ "$count" -ne "$expected" ]] || ! kill -0 "$pid" 2>/dev/null \
        || grep -Eq 'krellix\.plugin:.*(failed to load|bad IID|rejecting plugin)' "$work/smoke.log"; then
        cat "$work/smoke.log" >&2
        return 1
    fi
    kill -TERM "$pid"
    wait "$pid" 2>/dev/null || :
    pid=
}
launch 0
printf 'Extracted %s core package launched with no Krellix plugins.\n' "$arch"
if [[ "$#" -gt 0 ]]; then
    destination="$work/home/.config/krellix/plugins"
    mkdir "$destination"
    for addon in "$@"; do tar -xkzf "$addon" -C "$destination"; done
    # Optional helpers must run without inheriting a DYLD path from the builder.
    for helper in "$destination"/krellbt-battery "$destination"/krellspectrum-coreaudio; do
        [[ -x "$helper" ]]
        /usr/bin/codesign --verify --strict "$helper"
        /usr/bin/lipo "$helper" -verify_arch "$arch"
        if /usr/bin/otool -arch "$arch" -L "$helper" | grep -Eq '^[[:space:]]+(@|/opt/|/usr/local/)'; then
            printf 'Unexpected external helper dependency: %s\n' "$helper" >&2
            exit 1
        fi
    done
    launch "$#"
    /usr/bin/codesign --verify --deep --strict "$app"
    printf 'The same signed %s app loaded all %s independently installed Krellix plugins.\n' "$arch" "$#"
fi
