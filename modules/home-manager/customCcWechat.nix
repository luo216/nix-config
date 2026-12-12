{
  config,
  lib,
  pkgs,
  ...
}: let
  cfg = config.services.customCcWechat;
  home = config.home.homeDirectory;
in {
  options.services.customCcWechat = with lib; {
    enable = mkEnableOption "cc-wechat daemon (WeChat to Claude Code bridge)";

    package = mkOption {
      type = types.package;
      default = pkgs.nodejs_24;
      defaultText = lib.literalExpression "pkgs.nodejs_24";
      description = "Node.js runtime that executes the cc-wechat bundle.";
    };

    runtimeFile = mkOption {
      type = types.str;
      default = "${home}/.local/share/cc-wechat/cc-wechat.mjs";
      description = "Bundled daemon produced by Share/config/cc-wechat/install.sh.";
    };

    cwd = mkOption {
      type = types.str;
      default = "${home}/WorkSpace/bot";
      description = "Workspace the daemon launches Claude Code in.";
    };

    profile = mkOption {
      type = types.str;
      default = "default";
      description = "WeChat channel profile (WECHAT_PROFILE).";
    };

    # Claude Code CLI lives in ~/.npm-global/bin and is resolved through PATH,
    # so that directory must stay on PATH alongside the NixOS setuid wrappers.
    extraPath = mkOption {
      type = types.listOf types.str;
      default = [
        "/run/wrappers/bin"
        "${home}/.npm-global/bin"
        "/etc/profiles/per-user/${config.home.username}/bin"
        "/run/current-system/sw/bin"
        "/usr/local/bin"
        "/usr/bin"
        "/bin"
      ];
      description = "PATH entries for the daemon and its Claude Code child.";
    };
  };

  config = lib.mkIf cfg.enable {
    systemd.user.services.cc-wechat-daemon = {
      Unit = {
        Description = "cc-wechat daemon (WeChat to Claude Code, headless)";
        After = ["network-online.target"];
        Wants = ["network-online.target"];
      };

      Service = {
        Type = "simple";
        WorkingDirectory = cfg.cwd;
        Environment = [
          "PATH=${lib.concatStringsSep ":" cfg.extraPath}"
          "WECHAT_PROFILE=${cfg.profile}"
        ];
        ExecStart = "${cfg.package}/bin/node ${cfg.runtimeFile} daemon --cwd ${cfg.cwd}";
        Restart = "always";
        RestartSec = 5;
        KillMode = "mixed";
        TimeoutStopSec = 10;
      };

      Install = {
        WantedBy = ["default.target"];
      };
    };
  };
}
