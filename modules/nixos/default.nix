# Reusable NixOS option modules, one per file, registered here as
# outputs.nixosModules.<name>. File and attribute names use kebab-case.
{
  cf-ipv6-ddns = import ./cf-ipv6-ddns.nix;
  docker-easyconnect = import ./docker-easyconnect.nix;
  dnsmasq-dhcp = import ./dnsmasq-dhcp.nix;
  kdraw = import ./kdraw.nix;
  mihomo = import ./mihomo.nix;
  network-printers = import ./network-printers.nix;
  nps-ehang = import ./nps-ehang.nix;
  pixelbook-go-audio = import ./pixelbook-go-audio.nix;
  removable-storage = import ./removable-storage.nix;
  virtualization-host = import ./virtualization-host.nix;
  ventoy-insecure = import ./ventoy-insecure.nix;
  wine-gui-tools = import ./wine-gui-tools.nix;
}
