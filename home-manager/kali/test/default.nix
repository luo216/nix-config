# Standalone Home Manager profile for Kali (non-NixOS, user `test`).
#
# Scope: software and a shell environment only. Kali is a pentest distribution
# that already carries its own toolchain through apt, so this profile does not
# theme the desktop, does not manage GUI applications, and does not pull in
# fonts beyond what a terminal needs.
#
# Storage and credentials for fx / cc-switch / Claude Code are configured by
# hand after activation; nothing here writes a secret into the Nix store.
{
  config,
  outputs,
  pkgs,
  user,
  ...
}: {
  imports = [
    outputs.homeManagerModules.customTmux # Terminal multiplexer (tmux)
    outputs.homeManagerModules.customRainbarf # CPU load monitor used by the tmux status line
    outputs.homeManagerModules.customZsh # Shell (zsh)
    outputs.homeManagerModules.customMinimalFonts # Nerd Font + one CJK face + one emoji face
  ];

  # Kali is not NixOS, so Home Manager has to provide its own activation
  # environment instead of inheriting the system one.
  targets.genericLinux.enable = true;

  home = {
    inherit (user) username;
    homeDirectory = "/home/${user.username}";

    # fx's wrapper falls back to $HOME/Share/config only on synced hosts; on
    # Kali the key is provisioned by hand outside the Nix store.
    sessionVariables.DEEPSEEK_KEY_FILE = "${config.home.homeDirectory}/.config/secrets/api-key/deepseek-api.key";

    packages = with pkgs; [
      # === Terminal tools ===
      ripgrep
      bat
      fd
      eza
      zoxide
      fzf
      btop
      tree
      ncdu
      jq
      httpie
      file
      p7zip
      unrar
      sqlite

      # === Editor / version control ===
      neovim
      git
      gh
      lazygit
      uv

      # === AI tools ===
      fx # Vercel Labs coding agent; reads the DeepSeek key from a file at runtime
      cc-switch-cli # Provider switcher for Claude Code; DeepSeek provider added by hand
      claude-code # Needs ANTHROPIC_BASE_URL / ANTHROPIC_AUTH_TOKEN in the environment
    ];
  };

  programs = {
    git = {
      enable = true;
      lfs.enable = true;
      settings = {
        user = {
          name = "test";
          email = "pentest@example.com";
        };
      };
    };

    # Minimal font set: a patched monospace face for the tmux status line, one
    # CJK face, one emoji face. No serif/sans/Windows font families.
    customMinimalFonts.enable = true;

    customRainbarf = {
      enable = true;
      settings = {
        width = 30;
        rgb = true;
        nobattery = true;
      };
    };

    customTmux.enable = true;
    customZsh.enable = true;

    # File manager kept as-is: terminal UI, the GUI openers simply have no
    # effect in an SSH session.
    yazi = {
      enable = true;
      enableZshIntegration = true;
      enableBashIntegration = true;
      shellWrapperName = "ya";
      settings.mgr = {
        show_hidden = false;
        show_symlink = true;
      };
    };
  };
}
