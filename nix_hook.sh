#!/usr/bin/env bash

# Get the directory where this script is located
SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"

# --- Python Setup ---
VENV_PATH="$SCRIPT_DIR/.venv"

if [ -f "$SCRIPT_DIR/pyproject.toml" ]; then
    export UV_PROJECT_ENVIRONMENT="$VENV_PATH"
    uv sync --quiet --project "$SCRIPT_DIR"
    source "$VENV_PATH/bin/activate"
fi


# --- Helpers ---
if [[ "$OSTYPE" == "darwin"* ]]; then
    lsusb_mac() { system_profiler SPUSBDataType; }
    export -f lsusb_mac
    
    ls_stm32_dev_port() { ls /dev/cu.*; }
    export -f ls_stm32_dev_port
fi

# --- udev rules (Linux/WSL) ---
# Installs firmware/platform/udev/*.rules into /etc/udev/rules.d when missing or outdated.
# Needs sudo once, then silent until a rule in the repo changes.
install_udev_rules() {
    local src_dir="$SCRIPT_DIR/firmware/platform/udev"
    local dst_dir="/etc/udev/rules.d"
    local outdated=()
    local f
    for f in "$src_dir"/*.rules; do
        [ -f "$f" ] || continue
        cmp -s "$f" "$dst_dir/$(basename "$f")" || outdated+=("$f")
    done
    [ ${#outdated[@]} -eq 0 ] && return 0

    if [ ! -S /run/udev/control ]; then
        echo "udev isn't running, LHR udev rules not installed." >&2
        echo "  On WSL: add 'systemd=true' under [boot] in /etc/wsl.conf, then run 'wsl --shutdown' from Windows." >&2
        return 1
    fi

    echo "Installing LHR udev rules (sudo): ${outdated[*]##*/}" >&2
    sudo install -m 644 "${outdated[@]}" "$dst_dir/" \
        && sudo udevadm control --reload-rules \
        && sudo udevadm trigger --subsystem-match=tty --subsystem-match=usb
}

if [[ "$OSTYPE" == linux* ]]; then
    export -f install_udev_rules
    install_udev_rules
fi

# --- usbipd (WSL) ---
# WSL only sees USB devices that usbipd passes through from Windows. This keeps every LHR
# board (cafe:4002) attached to WSL, on any USB port, including after resets and replugs.
lhr_attach_loop() {
    local busid
    while :; do
        for busid in $(usbipd.exe list | awk '$2 == "cafe:4002" && !/Attached/ { print $1 }'); do
            usbipd.exe attach --wsl --busid "$busid"
        done
        sleep 1   # each check is a usbipd.exe call, ~0.1 s and ~40 ms of Windows CPU
    done
}

setup_usbipd() {
    local policies
    flock -n /tmp/lhr-usbipd.lock true || return 0   # attach loop already running
    if ! policies="$(usbipd.exe policy list 2>/dev/null)"; then
        echo "usbipd not found or out of date, LHR boards won't attach to WSL. Install it: https://learn.microsoft.com/en-us/windows/wsl/connect-usb" >&2
        return 1
    fi
    # lets `usbipd attach` take any LHR board without a per-board `usbipd bind` (admin, once)
    if ! grep -qi 'Allow *AutoBind.*cafe:4002' <<< "$policies"; then
        echo "Allowing LHR boards in usbipd, approve the Windows admin prompt" >&2
        powershell.exe -NoProfile -Command "Start-Process usbipd -Verb RunAs -Wait -WindowStyle Hidden \
            -ArgumentList 'policy add --effect Allow --operation AutoBind --hardware-id cafe:4002'" || return 1
    fi
    # setsid: outlives the shell; flock: one loop even if several shells load at once
    setsid flock -n /tmp/lhr-usbipd.lock bash -c "$(declare -f lhr_attach_loop); lhr_attach_loop" \
        </dev/null >>/tmp/lhr-usbipd.log 2>&1 & disown
}

if grep -qi microsoft /proc/version 2>/dev/null; then
    setup_usbipd
fi

# --- serial port symlinks (macOS) ---
# No udev on macOS, so mirror 72-lhr-cdc.rules: ~/dev/<board>_<port> -> /dev/cu.usbmodem*
# Read from the USB descriptors in ioreg. Lives in ~/dev since /dev needs root and is rebuilt every boot.
link_serial_ports() {
    local dir="$HOME/dev" want link path
    # "<link> <target>" per port. ioreg nests each CDC port as
    #   +-o <board>@<loc> > +-o <port name>@0 (control) > +-o IOUSBHostInterface@1 (data) > IOCalloutDevice
    want="$(ioreg -r -c IOUSBHostDevice -l -w0 | awk -F'"' -v dir="$dir" '
        /^\+-o/                    { lhr = 0 }
        $2 == "idVendor"           { lhr = ($3 ~ /= 51966/) }   # 0xcafe
        $2 == "USB Product Name"   { board = $4 }
        /<class IOUSBHostInterface/ && !/-o IOUSBHostInterface@/ { port = $0; sub(/^[ |]*\+-o /, "", port); sub(/@[0-9]+  <.*/, "", port) }
        $2 == "IOCalloutDevice" && lhr {
            name = board "_" port; gsub(/[^A-Za-z0-9#+.:=@_-]/, "_", name)   # like udev string_escape=replace
            print dir "/" name " " $4
        }' | sort)"
    # Only touch links for boards plugged in now; the rest stay until deleted.
    while read -r link path; do
        [ -n "$link" ] && [ "$(readlink "$link")" != "$path" ] || continue   # up to date
        mkdir -p "$dir"
        find "$dir/" -maxdepth 1 -type l -lname "$path" -delete   # another board's old link to this port
        ln -sf "$path" "$link" && echo "  $link -> $path" >&2
    done <<< "$want"
}

if [[ "$OSTYPE" == "darwin"* ]]; then
    export -f link_serial_ports
    link_serial_ports
fi
