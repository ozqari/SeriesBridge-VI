#!/bin/sh
# Install stored GitHub workflow(s) into .github/workflows/ (see github/README.md).
# Usage (checkout root):
#   sh src/cpp/tools/install_github_workflows.sh   # repo root contains src/cpp/
#   sh tools/install_github_workflows.sh           # repo root IS src/cpp/
set -eu

if [ -f "src/cpp/CMakeLists.txt" ]; then
  ROOT="src/cpp"
elif [ -f "./CMakeLists.txt" ]; then
  ROOT="."
else
  echo "cannot find native root: expected src/cpp/CMakeLists.txt or ./CMakeLists.txt" >&2
  exit 1
fi

echo "native root: $ROOT"
mkdir -p .github/workflows
for f in "$ROOT"/github/workflows/*.yml; do
  cp -f "$f" .github/workflows/
  echo "installed .github/workflows/$(basename "$f")"
done

if [ -f "$ROOT/gitignore.txt" ] && [ ! -f ".gitignore" ]; then
  cp -f "$ROOT/gitignore.txt" .gitignore
  echo "installed .gitignore (from gitignore.txt)"
else
  echo ".gitignore already exists or gitignore.txt missing; leaving it alone"
fi

echo "done. Review with: git status"
