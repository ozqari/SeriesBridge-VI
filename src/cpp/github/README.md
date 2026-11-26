# GitHub workflows (stored without the leading dot)

The Perchance `src/` store disallows leading-dot path segments, so a real
`.github/workflows/` directory cannot live here directly. The workflow
sources are therefore kept under `src/cpp/github/workflows/` and installed
into a git checkout with the helper below.

## Install into a git checkout

From the checkout root (the directory that will become the GitHub repo
root):

```powershell
# layout A: repo root contains src/cpp/ (whole Perchance src tree)
pwsh src/cpp/tools/install_github_workflows.ps1
# layout B: repo root IS src/cpp/ (native tree only)
pwsh tools/install_github_workflows.ps1
```

or with bash:

```sh
sh src/cpp/tools/install_github_workflows.sh   # layout A
sh tools/install_github_workflows.sh           # layout B
```

The installer copies:

- `github/workflows/release.yml` -> `.github/workflows/release.yml`
- `gitignore.txt` -> `.gitignore` (only if the checkout has no `.gitignore`)

Verify with `git status` before committing. Never commit build trees,
`seriesbridge_data/`, caches, dumps, game files, keys, or SDK material
(the installed `.gitignore` already excludes them).

## What `release.yml` does

Trigger: tag push `vX.Y.Z` (e.g. `v0.2.0`) or manual `workflow_dispatch`
(dry run: stages artifacts, publishes nothing).

1. `build-test-package` (windows-2022, `contents: read` + `actions: write`):
   checkout (no credentials kept) -> MSVC env -> resolve `SRC_DIR`
   (`src/cpp` if present, else `.`) and semver version from the tag ->
   `cmake -S <src> -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
   -DSERIESBRIDGE_WITH_QT=OFF` -> `cmake --build` ->
   `ctest --test-dir build/release --output-on-failure` -> stage
   `dist/SeriesBridge-<ver>-windows-x64/` (4 exes + shipped docs +
   `version.txt`) -> refuse blocked extensions (`*.xex/*.xvd/*.xvc/
   *.gdk/*.pdmp/*.dmp/*.pfx/*.pem/id_rsa*`) -> write minimal SPDX 2.3
   `sbom.spdx.json` -> zip + `SHA256SUMS.txt` -> upload artifact
   `seriesbridge-dist` (90 days).
2. `publish` (ubuntu-24.04, `contents: write` + `actions: read`, tag pushes
   only): download artifact -> `sha256sum -c SHA256SUMS.txt` (hash-verify,
   never execute) -> `gh release create` with generated notes (zip + SBOM +
   sums + notes). `0.*` versions are marked `--prerelease`.

Pinned actions (immutable SHA, version in comment in the workflow file):

- `actions/checkout` v4.2.2
- `ilammy/msvc-dev-cmd` v1.13.0 (Developer Command Prompt env for Ninja+MSVC)
- `actions/upload-artifact` v4.6.2
- `actions/download-artifact` v4.3.0

Release creation uses the preinstalled `gh` CLI, not a third-party action.

## Signing (current status: UNSIGNED)

There is no signing infrastructure yet, so the workflow states this
explicitly in `version.txt` and in every release's notes, and verification
is by `SHA256SUMS.txt` against the git tag/commit. When signing lands:

1. Add a dedicated `sign` job between packaging and publishing with its own
   minimal permissions, backed by a documented identity (e.g. Sigstore or
   a Windows code-signing cert held as an environment secret).
2. Publish the signature/certificate chain plus a verification command in
   the release notes.
3. Record the identity and verification method here and in `SECURITY.md`.

## Reproducibility

The workflow logs `cmake --version`, `ninja --version`, `cl` (first lines),
and the exact configure/build/test commands. To reproduce a release
locally on Windows 11 + MSVC + Ninja + CMake >= 3.26:

```powershell
cmake -S src/cpp -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DSERIESBRIDGE_WITH_QT=OFF
cmake --build build/release --config Release
ctest --test-dir build/release --output-on-failure
```

Byte-identical output across machines is NOT claimed: MSVC build paths,
timestamps, and toolchain revisions are not yet normalized. A successful
build is never treated as proof the binary matches reviewed source beyond
the tag/commit + hashes published on the Release page.
