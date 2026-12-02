# Security Policy

## Supported scope

Perdanga11 is a Windows desktop shell-integration utility (Start menu replacement). It uses global hooks, registry entries, file indexing, and process launch.

## Reporting a vulnerability

Please report security issues privately to the maintainers before public disclosure. Include:

- affected version/commit
- reproduction steps
- impact assessment
- proof-of-concept, if available

## Security notes

- Do not treat search input or config-derived targets as trusted commands.
- `runas`/elevated launches require explicit user confirmation.
- Shell integration writes to HKCU; uninstall/repair should only touch known Perdanga11 keys.
- Build artifacts in `bin/` and `build/` should not be treated as trusted release outputs without verification.

## Hardening status

See `audits/` for current audit findings and remediation status. Build verification and runtime security testing are required before closing remediation items.
