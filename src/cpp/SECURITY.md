# Security policy (native workspace)

## Supported versions

Only the `main` branch is supported. Tagged releases (`vX.Y.Z`, produced by
`.github/workflows/release.yml` installed from `src/cpp/github/workflows/`)
are the supported distribution points once they exist: each release page
carries the windows-x64 zip, SPDX SBOM, `SHA256SUMS.txt`, `version.txt`, and
generated notes. Verify downloads with the published SHA256 sums against the
git tag/commit. Artifacts are currently UNSIGNED (see
`src/cpp/github/README.md` for the signing plan); a matching tag + sum is
the integrity story until signing lands. Fixes land on `main` and are picked
up by the next tag; there is no separate patch branch.

## How to report a problem

Do **not** open a public issue for a security problem. Use the repository's
private vulnerability-reporting channel (GitHub private vulnerability
reporting once the repo is public; until then, contact a maintainer directly).

Include: what the problem is, how to reproduce it, and which commit you
tested. A small synthetic test case helps more than a long write-up.

Do **not** attach game files, dumps, keys, firmware, SDK material, tokens,
or anything else from a game package.

## What counts

- A write that escapes the overlay / controlled output directories.
- A console-style path that resolves outside its root.
- A crafted executable, shader, archive, texture, settings, IPC message, or
  cache entry that crashes a parser or runs code it should not.
- Logs or reports leaking paths, tokens, or names that do not belong to the title.
- DLL search-order, IPC ACL, or permission problems.

## Threat-model reminders

- Running a game executable uses that user's permissions. Process separation
  is **not** a sandbox; do not claim one without an explicit, tested Windows
  isolation design.
- No network access by default; diagnostics are local and opt-in.
- No administrator requirement for normal operation.

No warranty. Reports are handled when someone has time; there is no fixed
response target yet.
