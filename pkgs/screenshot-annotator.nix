{
  lib,
  stdenvNoCC,
  fetchFromGitHub,
  glib,
}:
stdenvNoCC.mkDerivation (finalAttrs: {
  pname = "gnome-shell-extension-screenshot-annotator";
  version = "unstable-2026-06-05";

  src = fetchFromGitHub {
    owner = "mmvill";
    repo = "gnome-screenshot-annotator";
    rev = "99638246dbc274625df413961d00f2a68bc560cf";
    hash = "sha256-4VUpBDzvKnyFaC69Ox0VaYQHcQ/t4KJwDf9wjGxLNUI=";
  };

  # glib-compile-schemas lives in the dev output.
  nativeBuildInputs = [glib.dev];

  # Upstream ships no LICENSE file, so keep the source pinned upstream instead
  # of vendoring it. Local fixes ride through this list:
  # - correct cairo writeToPng -> writeToPNG (GJS binding only has the latter;
  #   the TypeError made saves fall into a python3+pycairo fallback that is
  #   absent on NixOS, silently dropping every annotation)
  # - add a freehand pen tool (upstream only has area-based tools)
  patches = [./screenshot-annotator/local-fixes.patch];

  dontConfigure = true;
  dontBuild = true;

  installPhase = ''
    runHook preInstall
    ext="$out/share/gnome-shell/extensions/screenshot-annotator@mmvill.github.io"
    mkdir -p "$ext/schemas" "$ext/icons"
    cp extension.js annotatorPanel.js prefs.js stylesheet.css metadata.json "$ext/"
    cp schemas/*.xml "$ext/schemas/"
    cp icons/*.svg "$ext/icons/"
    glib-compile-schemas "$ext/schemas"
    runHook postInstall
  '';

  passthru.extensionUuid = "screenshot-annotator@mmvill.github.io";

  meta = with lib; {
    description = "GNOME Shell extension adding annotation tools to the native screenshot UI";
    homepage = "https://github.com/mmvill/gnome-screenshot-annotator";
    platforms = platforms.linux;
  };
})
