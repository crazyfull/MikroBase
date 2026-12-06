#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
VERSION="${TAILWIND_VERSION:-4.1.11}"

# Install the pinned CLI and its engine at the repository root so the CSS
# @import resolver can find the tailwindcss package from ui/tailwind.css.
npm install --no-save --no-package-lock --no-audit --no-fund \
  "tailwindcss@${VERSION}" "@tailwindcss/cli@${VERSION}"

"$ROOT/node_modules/.bin/tailwindcss" -i ui/tailwind.css -o ui/admin/res/tailwind.css --minify
cp ui/admin/res/tailwind.css ui/user/res/tailwind.css
