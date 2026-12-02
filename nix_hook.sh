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

# --- serial port symlinks (macOS) ---
# No udev on macOS, so mirror 99-lhr-cdc.rules: /dev/<board>_<port> -> /dev/cu.usbmodem*
# Read from the USB descriptors in ioreg. /dev needs root and is rebuilt every boot.
link_serial_ports() {
    local want have link path
    # "<link> <target>" per port. ioreg nests each CDC port as
    #   +-o <board>@<loc> > +-o <port name>@0 (control) > +-o IOUSBHostInterface@1 (data) > IOCalloutDevice
    want="$(ioreg -r -c IOUSBHostDevice -l -w0 | awk -F'"' '
        /^\+-o/                    { lhr = 0 }
        $2 == "idVendor"           { lhr = ($3 ~ /= 51966/) }   # 0xcafe
        $2 == "USB Product Name"   { board = $4 }
        /<class IOUSBHostInterface/ && !/-o IOUSBHostInterface@/ { port = $0; sub(/^[ |]*\+-o /, "", port); sub(/@[0-9]+  <.*/, "", port) }
        $2 == "IOCalloutDevice" && lhr {
            name = board "_" port; gsub(/[^A-Za-z0-9#+.:=@_-]/, "_", name)   # like udev string_escape=replace
            print "/dev/" name " " $4
        }' | sort)"
    # same format for the links we already made
    have="$(for link in /dev/*; do
        [[ -L "$link" && "$(readlink "$link")" == /dev/cu.usbmodem* ]] && echo "$link $(readlink "$link")"
    done | sort)"
    [ "$want" = "$have" ] && return 0    # up to date, no sudo

    echo "Updating LHR serial port links in /dev (sudo)" >&2
    sudo find /dev/ -maxdepth 1 -type l -lname '/dev/cu.usbmodem*' -delete
    while read -r link path; do
        [ -n "$link" ] && sudo ln -sf "$path" "$link" && echo "  $link -> $path" >&2
    done <<< "$want"
}

if [[ "$OSTYPE" == "darwin"* ]]; then
    export -f link_serial_ports
    link_serial_ports
fi
