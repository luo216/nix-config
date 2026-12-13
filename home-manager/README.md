# Home Manager Configurations

Home Manager entries use the layout:

```text
home-manager/configuration.nix
home-manager/<hostname>/<username>/default.nix
```

`home-manager/configuration.nix` is called by both integrated and standalone
outputs with `host` and `user`. It dynamically imports
`home-manager/<hostname>/<username>/default.nix`, then applies shared Home
Manager defaults:

- `home.stateVersion`
- `systemd.user.startServices`
- Home Manager CLI enablement
- Home Manager garbage collection
- Standalone-only Stylix, overlays, and unfree-package policy

The same entry is used in one of two modes:

- Integrated host (`withHomeManager = true`): loaded by `outputs/nixos-configs.nix`.
- Non-NixOS host (`nixos = false`): exported standalone by `outputs/home-configs.nix`.

`hasee` and `pixelbook` are integrated; `test@kali` is exported as a standalone
Home Manager configuration. `vps` is a NixOS host without Home Manager
(`withHomeManager = false`). Integrated hosts manage `primaryUser` with Home
Manager; standalone hosts generate Home Manager outputs for every listed user.

The output code checks `home-manager/<hostname>/<username>/default.nix` and
stops evaluation with the exact missing path. It does not create or modify the
file.

## Layout

Home Manager configuration is kept at the user entry point. Shared behavior is
not split into `profiles/`; if a host or user needs a package, desktop setting,
or service, put it directly in:

```text
home-manager/<hostname>/<username>/default.nix
```

This keeps hasee, pixelbook, and standalone Kali easy to inspect and modify
without chasing profile composition.

Custom option modules remain under `modules/home-manager/` with namespaces such
as `programs.customZsh` and `programs.customGhostty`. These modules encapsulate
program details, but each user file decides which modules to import and enable.

Root's system account and SSH keys remain in `nixos/users/`; root is not managed
by Home Manager.

## Standalone Hosts

For a non-NixOS host (`nixos = false`):

```bash
nix run .#home-manager -- switch --flake .#<user>@<host>
```

Standalone outputs are generated for every user listed on standalone hosts.
Missing HM entries fail during evaluation.

Kali uses this mode:

```bash
nix run path:.#home-manager -- switch --flake path:.#test@kali -b hm-backup
```

## Kali Bootstrap

Kali is not managed by NixOS, so user creation, SSH access, sudo, the Nix
daemon, and the fx / Claude Code credentials are one-time imperative steps.
Everything else (packages, zsh, tmux, fonts) comes from the standalone
`test@kali` profile.

The VM lives on the `images` pool (`/data/libvirt/images` on Hasee). Its
address is DHCP, so resolve it each time instead of assuming one:

```bash
virsh --connect qemu:///system domifaddr kali-2026-2
```

### 1. User, SSH key, sudo

Connect as the default Kali user (`kali`/`kali` on the official qemu image)
and create `test`. zsh comes from apt so the login shell exists before Home
Manager runs:

```bash
export KALI=<ip-from-domifaddr>

ssh kali@$KALI

sudo apt-get update
sudo apt-get install -y zsh
sudo useradd --create-home --shell /usr/bin/zsh --groups sudo test
sudo install -d -m 0700 -o test -g test /home/test/.ssh
sudoedit /home/test/.ssh/authorized_keys   # paste Hasee ~/.ssh/id_ed25519.pub
sudo chown test:test /home/test/.ssh/authorized_keys
sudo chmod 0600 /home/test/.ssh/authorized_keys

echo 'test ALL=(ALL:ALL) ALL' \
  | sudo tee /etc/sudoers.d/90-test >/dev/null
sudo chmod 0440 /etc/sudoers.d/90-test
sudo visudo -cf /etc/sudoers.d/90-test

# Give test a password: lightdm needs one for the graphical login, and sudo
# authenticates with it. No NOPASSWD rule by design.
sudo passwd test
```

Verify key-only access from Hasee:

```bash
ssh -o BatchMode=yes test@$KALI 'id'
```

Remote automation that needs root must now authenticate: use `ssh -tt` and
answer the prompt, or `echo <password> | sudo -S <command>`.

### 2. Nix (official multi-user installer)

Install with the official script, not apt. The installer creates the `nixbld`
build users, `/nix`, and the `nix-daemon` systemd units; run it as `test` and
it will call sudo, prompting for test's password:

```bash
ssh test@$KALI
curl -L https://nixos.org/nix/install | sh -s -- --daemon
```

Enable flakes and point at public mirrors. Keep the installer's
`build-users-group = nixbld` line, or builds fail later:

```bash
sudo tee /etc/nix/nix.conf >/dev/null <<'CONF'
build-users-group = nixbld
experimental-features = nix-command flakes
trusted-users = root test
substituters = https://mirrors.tuna.tsinghua.edu.cn/nix-channels/store https://mirrors.ustc.edu.cn/nix-channels/store https://cache.nixos.org https://nix-community.cachix.org
trusted-public-keys = cache.nixos.org-1:6NCHdD59X431o0gWypbMrAURkbJ16ZPMQFGspcDShjY= nix-community.cachix.org-1:mB9FSh9qf2dCimDSUo8Zy7bkq5CX+/rkCWyvRCYg3Fs=
CONF
sudo systemctl restart nix-daemon.service
```

Non-interactive SSH does not read `/etc/profile.d/nix.sh`; prefix the daemon
profile explicitly in remote commands:

```bash
ssh test@$KALI 'export PATH=/nix/var/nix/profiles/default/bin:$PATH; nix --version'
```

### 3. Synchronize and activate

`secrets/local.nix` holds Hasee's plaintext keys and must never reach the
pentest VM. The Kali profile does not read `outputs.secrets`, so evaluation
still succeeds without it:

```bash
rsync -a --delete \
  --exclude .git \
  --exclude .codex \
  --exclude result \
  --exclude secrets/local.nix \
  /home/steve/nix-config/ \
  test@$KALI:/home/test/nix-config/

ssh test@$KALI
export PATH=/nix/var/nix/profiles/default/bin:$PATH
cd ~/nix-config
nix flake check --no-build path:.
nix run path:.#home-manager -- switch --flake path:.#test@kali -b hm-backup
```

The backup suffix keeps Kali's original `.zshrc` as `.zshrc.hm-backup` during
the first activation. The profile does not manage GUI applications, so Kali's
native QTerminal remains the default.

SSH from Hasee's Ghostty terminal sends `TERM=xterm-ghostty`, which has no
terminfo entry on Debian. zsh then falls back to a broken display mode where
typed characters appear duplicated. Install the compiled entry into the user
database once:

```bash
ssh test@$KALI 'mkdir -p ~/.terminfo/x'
scp "$(nix build nixpkgs#ghostty.terminfo --no-link --print-out-paths)/share/terminfo/x/xterm-ghostty" \
  test@$KALI:/home/test/.terminfo/x/
```

Verify with `ssh test@$KALI` and check that typing does not leave leftovers.

### 4. Credentials (by hand, outside the Nix store)

Provision the DeepSeek key once at a path owned by `test` (mode 600). The VM
uses a dedicated key (`secrets/api-key/deepseek-api-vm.key` on Hasee), separate
from the host key so a compromised VM can be cut off by deleting just that one
key in the DeepSeek console:

```bash
ssh test@$KALI
install -d -m 0700 ~/.config/secrets/api-key
# paste the sk- line from Hasee's Share/config/secrets/api-key/deepseek-api-vm.key
install -m 0600 /dev/stdin ~/.config/secrets/api-key/deepseek-api.key
```

The profile exports `DEEPSEEK_KEY_FILE` at that path, so `fx` finds the key
without any further setup; `~/.fx/settings.json` only holds the DeepSeek
provider definition (`deepseek-flash`, `https://api.deepseek.com/v1`).

Claude Code goes through cc-switch. The built-in `deepseek` template is
Codex-only, so register a custom Claude provider. The model must be a full
Anthropic-style ID: DeepSeek rejects the bare alias `haiku`.

```bash
cc-switch -a claude provider add --template custom --id deepseek --name DeepSeek \
  --base-url https://api.deepseek.com/anthropic \
  --api-key "$(cat ~/.config/secrets/api-key/deepseek-api.key)" \
  --model claude-haiku-5-5-20251001
cc-switch -a claude provider switch deepseek
chmod 600 ~/.claude/settings.json
```

cc-switch writes the token into `~/.claude/settings.json`, whose `env` block
overrides any exported `ANTHROPIC_*` variables; fix the model there if it is
ever changed to a bare alias.

Smoke test:

```bash
fx ask "reply with exactly: ok"
claude -p "reply with exactly: ok"
```
