# Reusable Modules

`outputs/modules.nix` exports these modules as `outputs.nixosModules` and
`outputs.homeManagerModules`.

## Home Manager Modules

| Module | Namespace | Purpose |
|--------|-----------|---------|
| `customCpa` | `services.customCpa` | CPA proxy client |
| `customCtfMsf` | `programs.customCtfMsf` | Metasploit and exploit tooling |
| `customFcitx5` | `programs.customFcitx5` | Chinese input method |
| `customFonts` | `programs.customFonts` | User fonts and fontconfig |
| `customGhostty` | `programs.customGhostty` | Ghostty terminal |
| `customLftp` | `programs.customLftp` | lftp with GBK defaults |
| `customRainbarf` | `programs.customRainbarf` | tmux resource monitor |
| `customTemplates` | `programs.customTemplates` | Static file mappings |
| `customTmux` | `programs.customTmux` | tmux configuration |
| `customYazi` | `programs.customYazi` | Yazi file manager |
| `customZsh` | `programs.customZsh` | Zsh environment |

## NixOS Modules

| Module | Purpose |
|--------|---------|
| `cf-ipv6-ddns` | Cloudflare IPv6 DDNS updater |
| `docker-easyconnect` | EasyConnect VPN container |
| `dnsmasq-dhcp` | Optional DHCP server |
| `kdraw` | 奎享 writing-robot host software and serial permissions |
| `mihomo` | Mihomo proxy daemon (Clash Verge replacement) |
| `network-printers` | Declarative network printers |
| `nps-ehang` | NPS reverse proxy service |
| `pixelbook-go-audio` | Pixelbook Go AVS audio support |
| `removable-storage` | Removable media drivers and repair tools |
| `virtualization-host` | libvirt, QEMU, virt-manager, and TPM support |
| `ventoy-insecure` | Ventoy insecure-package allowance |
| `wine-gui-tools` | Wine GUI runtime support |

Host workstation policy is kept directly under `nixos/config/<hostname>/`.
`modules/nixos/` is reserved for reusable option modules and small focused
support modules.

NixOS user modules are not reusable modules. They live under:

```text
nixos/users/<hostname>/<username>/default.nix
```

## Templates

`modules/templates/` contains static assets used by modules, one folder per
template: wallpapers, certificates, input-method themes, tmux files, Pixelbook
audio firmware, and the mihomo runtime config template (placeholders are
substituted from `secrets/local.nix` at eval time). Third-party plugin README
files are preserved unchanged.
