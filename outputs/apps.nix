# Convenience apps: the Home Manager CLI and deploy-rs CLI pinned by this flake.
{
  forAllSystems,
  inputs,
}: let
  inherit (inputs) home-manager deploy-rs;
in {
  apps = forAllSystems (system: {
    home-manager = {
      type = "app";
      program = "${home-manager.packages.${system}.default}/bin/home-manager";
      meta.description = "Run the Home Manager CLI pinned by this flake";
    };
    deploy = {
      type = "app";
      program = "${deploy-rs.packages.${system}.default}/bin/deploy";
      meta.description = "Run deploy-rs for the deployment nodes defined by this flake";
    };
  });
}
