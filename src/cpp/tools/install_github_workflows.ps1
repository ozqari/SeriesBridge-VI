# Copies the stored GitHub workflow(s) into `.github/workflows/` in a real git
# checkout. Run from the checkout root (see src/cpp/github/README.md).
# Layout A (repo root contains src/cpp/):  pwsh src/cpp/tools/install_github_workflows.ps1
# Layout B (repo root IS src/cpp/):        pwsh tools/install_github_workflows.ps1
$ErrorActionPreference = "Stop"

function Find-NativeRoot {
  if (Test-Path "src/cpp/CMakeLists.txt") { return "src/cpp" }
  if (Test-Path "./CMakeLists.txt") { return "." }
  throw "cannot find native root: expected src/cpp/CMakeLists.txt or ./CMakeLists.txt"
}

$root = Find-NativeRoot
Write-Host "native root: $root"
$srcWorkflows = Join-Path $root "github/workflows"
if (-not (Test-Path $srcWorkflows)) { throw "missing $srcWorkflows" }
New-Item -ItemType Directory -Force -Path ".github/workflows" | Out-Null
Get-ChildItem -File (Join-Path $srcWorkflows "*.yml") | ForEach-Object {
  Copy-Item $_.FullName ".github/workflows/$($_.Name)" -Force
  Write-Host "installed .github/workflows/$($_.Name)"
}
$giSrc = Join-Path $root "gitignore.txt"
if ((Test-Path $giSrc) -and (-not (Test-Path ".gitignore"))) {
  Copy-Item $giSrc ".gitignore" -Force
  Write-Host "installed .gitignore (from gitignore.txt)"
} else {
  Write-Host ".gitignore already exists or gitignore.txt missing; leaving it alone"
}
Write-Host "done. Review with: git status"
