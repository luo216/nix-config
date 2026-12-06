# Mihomo proxy daemon shared by hasee and pixelbook, replacing the Clash Verge
# GUI (hasee 2026-12-06, pixelbook 2026-12-06). The runtime YAML template lives
# in ../templates/mihomo/mihomo.yaml; hosts opt in by importing this module once, and
# secrets are substituted at eval time.
{
  lib,
  outputs,
  pkgs,
  ...
}: let
  secrets = outputs.secrets;

  configFile =
    pkgs.writeText "mihomo-config.yaml"
    (lib.replaceStrings
      ["@MIHOMO_SECRET@" "@MIHOMO_SUB_URL@"]
      [secrets.mihomoSecret secrets.mihomoSubUrl]
      (builtins.readFile ../templates/mihomo/mihomo.yaml));

  # The subscription host stalls on direct fetches from this network, so the
  # refresh goes through the local mixed-port first; nodes cached in sub.yaml
  # make that proxy available from the first boot on.
  subUpdate = pkgs.writeShellScript "mihomo-sub-update" ''
    set -euo pipefail
    tmp=$(mktemp)
    trap 'rm -f "$tmp"' EXIT
    # The airport only returns Clash YAML when a Clash UA is present; otherwise
    # it serves a base64 list that the provider cannot parse.
    fetch() { ${pkgs.curl}/bin/curl -fsSL --retry 2 --retry-delay 5 -m 120 \
      -A clash-verge/v2.4.7 "$@" -o "$tmp"; }
    if ! fetch -x http://127.0.0.1:7897 "${secrets.mihomoSubUrl}"; then
      echo "proxy fetch failed, retrying direct" >&2
      fetch "${secrets.mihomoSubUrl}"
    fi
    ${pkgs.gnugrep}/bin/grep -q '^proxies:' "$tmp" || {
      echo "invalid subscription payload" >&2
      exit 1
    }
    install -m 644 "$tmp" /var/lib/private/mihomo/sub.yaml
    ${pkgs.curl}/bin/curl -fsS -X PUT \
      -H "Authorization: Bearer ${secrets.mihomoSecret}" \
      http://127.0.0.1:9097/providers/proxies/smjc
  '';
in {
  services.mihomo = {
    enable = true;
    tunMode = true;
    webui = pkgs.metacubexd;
    configFile = configFile;
  };

  # The nixpkgs module closes the device allow-list, which blocks /dev/net/tun.
  systemd.services.mihomo.serviceConfig.DeviceAllow = lib.mkForce ["/dev/net/tun rwm"];

  systemd.services.mihomo-sub-update = {
    description = "Refresh Mihomo subscription";
    after = ["mihomo.service"];
    wants = ["mihomo.service"];
    serviceConfig = {
      Type = "oneshot";
      ExecStart = subUpdate;
      TimeoutStartSec = "10min";
    };
  };

  systemd.timers.mihomo-sub-update = {
    wantedBy = ["timers.target"];
    timerConfig = {
      OnBootSec = "10min";
      OnCalendar = "daily";
      RandomizedDelaySec = 3600;
      Persistent = true;
    };
  };
}
