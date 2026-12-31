#!/usr/bin/env bash
set -e

# Colors
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m'

OS="$(uname -s)"

# No umbrella sudo privilege when running script
if [[ $EUID -eq 0 ]]; then
    echo -e "${RED}Don't run this script with sudo or as root.${NC}"
    echo "Run it as your normal user, it will ask for your password when needed:"
    echo "./nix_install.sh"
    exit 1
fi

echo -e "${GREEN}Checking Nix installation...${NC}"

# Handle pre-existing Nix backup issue (Linux only)
if [[ "$OS" == "Linux" && -f /etc/bash.bashrc.backup-before-nix ]]; then
    echo -e "${YELLOW}Existing /etc/bash.bashrc.backup-before-nix found. Renaming it...${NC}"
    sudo mv /etc/bash.bashrc.backup-before-nix /etc/bash.bashrc.backup-before-nix."$(date +%s)"
fi

# Install nix if missing
if ! command -v nix &>/dev/null; then
    echo -e "${YELLOW}Nix is not installed. Installing...${NC}"
    if [[ "$OS" == "Darwin" ]]; then
        sh <(curl -L https://nixos.org/nix/install)
    else
        sh <(curl -L https://nixos.org/nix/install) --daemon
    fi
else
    echo -e "${GREEN}Nix is already installed.${NC}"
fi

echo -e "${GREEN}Detecting Nix installation type...${NC}"

CONFIG_FILE="$HOME/.config/nix/nix.conf"
NEED_RESTART=false

if [[ "$OS" == "Linux" ]]; then
    if systemctl list-units --type=service 2>/dev/null | grep -q nix-daemon.service; then
        if [ "$(id -u)" -eq 0 ]; then
            CONFIG_FILE="/etc/nix/nix.conf"
        else
            CONFIG_FILE="$HOME/.config/nix/nix.conf"
        fi
        NEED_RESTART=true
        echo -e "${YELLOW}Multi-user Nix detected.${NC}"
    else
        echo -e "${YELLOW}Single-user Nix detected.${NC}"
    fi
else
    # On macOS, Nix always installs multi-user via launchctl
    CONFIG_FILE="/etc/nix/nix.conf"
    NEED_RESTART=true
    echo -e "${YELLOW}Multi-user Nix (macOS launchctl) detected.${NC}"
fi

echo -e "Using config file: ${GREEN}$CONFIG_FILE${NC}"

# Create config dir if missing
sudo mkdir -p "$(dirname "$CONFIG_FILE")"

# Add flakes support
if grep -q "experimental-features" "$CONFIG_FILE" 2>/dev/null; then
    if grep -q "nix-command" "$CONFIG_FILE" && grep -q "flakes" "$CONFIG_FILE"; then
        echo -e "${GREEN}Flakes already enabled.${NC}"
    else
        echo -e "${YELLOW}Updating experimental-features line...${NC}"
        if [[ "$OS" == "Darwin" ]]; then
            sudo sed -i '' '/experimental-features/ s/$/ nix-command flakes/' "$CONFIG_FILE"
        else
            sudo sed -i '/experimental-features/ s/$/ nix-command flakes/' "$CONFIG_FILE"
        fi
    fi
else
    echo -e "${YELLOW}Adding flakes support...${NC}"
    echo "experimental-features = nix-command flakes" | sudo tee -a "$CONFIG_FILE" >/dev/null
fi

# Restart daemon if needed
if $NEED_RESTART; then
    if [[ "$OS" == "Linux" ]]; then
        echo -e "${YELLOW}Restarting nix-daemon (systemd)...${NC}"
        sudo systemctl restart nix-daemon
    elif [[ "$OS" == "Darwin" ]]; then
        echo -e "${YELLOW}Restarting nix-daemon (launchctl)...${NC}"
        sudo launchctl kickstart -k system/org.nixos.nix-daemon
    fi
fi

# Load nix profile
if [ -e "$HOME/.nix-profile/etc/profile.d/nix.sh" ]; then
    source "$HOME/.nix-profile/etc/profile.d/nix.sh"
elif [ -e "/nix/var/nix/profiles/default/etc/profile.d/nix-daemon.sh" ]; then
    source "/nix/var/nix/profiles/default/etc/profile.d/nix-daemon.sh"
fi

# Verify flake commands work
echo -e "${GREEN}Verifying flake support...${NC}"
if nix flake --help &>/dev/null; then
    echo -e "${GREEN}Flakes are now fully enabled!${NC}"
else
    echo -e "${RED}Something went wrong: flake commands not working.${NC}"
fi

# Linux-only nix-bin (skip on macOS)
if [[ "$OS" == "Linux" ]]; then
    sudo apt-get update -o Acquire::Retries=3
    sudo apt-get install -y --fix-missing nix-bin || true
fi

# use nix-direnv, faster nix packages within direnv
echo -e "${GREEN}Setting up direnv...${NC}"
command -v direnv &>/dev/null || nix profile install nixpkgs#direnv
[ -f "$HOME/.nix-profile/share/nix-direnv/direnvrc" ] || nix profile install nixpkgs#nix-direnv
# setup direnv.toml so nix env populates on cd 
# hide env diff to mute boatload of console output
mkdir -p "$HOME/.config/direnv"
grep -qF nix-direnv/direnvrc "$HOME/.config/direnv/direnvrc" 2>/dev/null ||
    echo 'source "$HOME/.nix-profile/share/nix-direnv/direnvrc"' >> "$HOME/.config/direnv/direnvrc"
grep -q hide_env_diff "$HOME/.config/direnv/direnv.toml" 2>/dev/null ||
    printf '[global]\nhide_env_diff = true\n' >> "$HOME/.config/direnv/direnv.toml"

# --- Add shell prompt hook for flakes ---
USER_SHELL="$(basename "$SHELL")"

NIX_SNIPPET='
# Nix
if [ -e "/nix/var/nix/profiles/default/etc/profile.d/nix-daemon.sh" ]; then
  . "/nix/var/nix/profiles/default/etc/profile.d/nix-daemon.sh"
fi
# End Nix
'
# direnv bash
DIRENV_SNIPPET_BASH='
# direnv
eval "$(direnv hook bash)"
# End direnv
'
# direnv zsh
DIRENV_SNIPPET_ZSH='
# direnv
eval "$(direnv hook zsh)"
# End direnv
'

add_snippet_if_missing() {
    local file="$1" marker="$2" snippet="$3"
    [ -f "$file" ] && ! grep -q "$marker" "$file" 2>/dev/null && echo "$snippet" >> "$file"
    return 0
}

case "$USER_SHELL" in
    zsh)
        add_snippet_if_missing "$HOME/.zshrc" "nix-daemon.sh" "$NIX_SNIPPET"
        add_snippet_if_missing "$HOME/.zshrc" "direnv hook" "$DIRENV_SNIPPET_ZSH"
        ;;
    bash)
        add_snippet_if_missing "$HOME/.bashrc" "nix-daemon.sh" "$NIX_SNIPPET"
        add_snippet_if_missing "$HOME/.bashrc" "direnv hook" "$DIRENV_SNIPPET_BASH"
        ;;
    *)
        echo -e "${YELLOW}Unknown shell ($USER_SHELL). Falling back to ~/.profile${NC}"
        add_snippet_if_missing "$HOME/.profile" "nix-daemon.sh" "$NIX_SNIPPET"
        ;;
esac

# Optional: also add to ~/.profile for broader compatibility (login shells, SSH, etc.)
add_snippet_if_missing "$HOME/.profile" "nix-daemon.sh" "$NIX_SNIPPET"

# Reload current shell config
echo -e "${YELLOW}Reloading shell configuration...${NC}"
if [[ -n "$ZSH_VERSION" ]]; then
    source "$HOME/.zshrc"
elif [[ -n "$BASH_VERSION" ]]; then
    source "$HOME/.bashrc"
else
    source "$HOME/.profile"
fi

echo -e "${GREEN}✅ Nix installation finished. Restart your shell to see ❄ when inside a flake.${NC}"
