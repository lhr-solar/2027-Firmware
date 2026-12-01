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

    # sudo prompts on /dev/tty, only try if we have one (or sudo needs no password)
    if sudo -n true 2>/dev/null || { : >/dev/tty; } 2>/dev/null; then
        echo "Installing LHR udev rules (sudo): ${outdated[*]##*/}" >&2
        sudo install -m 644 "${outdated[@]}" "$dst_dir/" \
            && sudo udevadm control --reload-rules \
            && sudo udevadm trigger --subsystem-match=tty --subsystem-match=usb
    else
        echo "LHR udev rules missing or outdated, run: lhr_install_udev_rules" >&2
        return 1
    fi
}

if [[ "$OSTYPE" == linux* ]]; then
    export -f install_udev_rules
    install_udev_rules
fi
