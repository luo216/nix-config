# fx coding agent from Vercel Labs: a prebuilt static Zig binary.
# The wrapper injects DEEPSEEK_API_KEY from the shared secrets store at runtime,
# so no credential is written into the Nix store or ~/.fx/settings.json.
{
  lib,
  stdenvNoCC,
  fetchurl,
}:
stdenvNoCC.mkDerivation (finalAttrs: {
  pname = "fx";
  version = "0.0.20";

  src = fetchurl {
    url = "https://github.com/vercel-labs/fx/releases/download/v${finalAttrs.version}/fx-linux-x86_64.tar.gz";
    hash = "sha256-IL1hrD0FWDRNVA8RTQUIj8n59M/qz+05TnhcmsWvaEo=";
  };

  sourceRoot = ".";

  installPhase = ''
    runHook preInstall
    mkdir -p $out/libexec $out/bin
    install -m755 fx $out/libexec/fx

    cat > $out/bin/fx <<'WRAPPER'
    #!/usr/bin/env bash
    set -euo pipefail
    key_file="''${DEEPSEEK_KEY_FILE:-$HOME/Share/config/secrets/api-key/deepseek-api.key}"
    if [ -z "''${DEEPSEEK_API_KEY:-}" ] && [ -r "$key_file" ]; then
      DEEPSEEK_API_KEY="$(awk '/^sk-/{k=$0} END{print k}' "$key_file")"
      export DEEPSEEK_API_KEY
    fi
    exec "@out@/libexec/fx" "$@"
    WRAPPER

    substituteInPlace $out/bin/fx --replace-fail '@out@' "$out"
    chmod 755 $out/bin/fx
    runHook postInstall
  '';

  meta = {
    description = "Tiny, open, embeddable native coding agent";
    homepage = "https://fx.sh";
    license = lib.licenses.asl20;
    platforms = ["x86_64-linux"];
    mainProgram = "fx";
  };
})
