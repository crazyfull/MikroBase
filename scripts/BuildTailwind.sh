#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
VERSION="${TAILWIND_VERSION:-4.1.11}"
npx --yes "@tailwindcss/cli@${VERSION}" -i ui/tailwind.css -o ui/admin/res/tailwind.css --minify
cp ui/admin/res/tailwind.css ui/user/res/tailwind.css
