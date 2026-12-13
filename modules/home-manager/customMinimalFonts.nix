# Minimal terminal font set for non-NixOS standalone Home Manager hosts.
#
# The full customFonts set (CJK serif/sans/mono, Windows teaching fonts, symbol
# coverage) targets desktops that render GUI text. A headless or terminal-only
# host only needs three things: a patched monospace font for tmux/prompt glyphs,
# one CJK face so Chinese output is readable, and one emoji face. Keeping this
# separate from customFonts means the desktop hosts keep their full set.
{
  config,
  pkgs,
  lib,
  ...
}:
with lib; let
  cfg = config.programs.customMinimalFonts;
in {
  options.programs.customMinimalFonts = {
    enable = mkEnableOption "minimal terminal font set (Nerd Font, one CJK face, one emoji face)";

    cjkFont = mkOption {
      type = types.package;
      default = pkgs.wqy_microhei;
      defaultText = "pkgs.wqy_microhei";
      description = "Single CJK font package. Its fontconfig family name is used as the fallback.";
    };

    cjkFamily = mkOption {
      type = types.str;
      default = "WenQuanYi Micro Hei";
      defaultText = ''"WenQuanYi Micro Hei"'';
      description = "Fontconfig family name of cjkFont.";
    };

    emojiFont = mkOption {
      type = types.package;
      default = pkgs.noto-fonts-color-emoji;
      defaultText = "pkgs.noto-fonts-color-emoji";
      description = "Single emoji font package.";
    };
  };

  config = mkIf cfg.enable {
    # fonts.fontconfig.enable makes Home Manager write ~/.config/fontconfig/conf.d
    # so fontconfig picks up the profile's share/fonts directory. On a non-NixOS
    # host that is what makes these packages visible at all.
    fonts.fontconfig = {
      enable = true;
      defaultFonts = {
        monospace = ["Hack Nerd Font Mono" cfg.cjkFamily "Noto Color Emoji"];
        sansSerif = ["Hack Nerd Font Mono" cfg.cjkFamily "Noto Color Emoji"];
        serif = [cfg.cjkFamily "Noto Color Emoji"];
        emoji = ["Noto Color Emoji"];
      };
    };

    home.packages = [
      pkgs.nerd-fonts.hack
      cfg.cjkFont
      cfg.emojiFont
    ];
  };
}
