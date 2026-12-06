# Secrets

`local.nix` is the single plaintext attribute set in the working tree; git
stores it encrypted by git-crypt (see the `filter=git-crypt` rule in
`.gitattributes`). `outputs/default.nix` exposes it as `outputs.secrets` and
modules read attributes from there.

The unlock, editing, and adding-a-secret workflows are documented under
"Secret Management" in the top-level README. The git-crypt key lives outside
the repository at `~/.config/git-crypt/nix-config.key`; never commit it.
