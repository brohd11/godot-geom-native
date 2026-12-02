#!/usr/bin/env bash
# Fetches godot-cpp (not committed) at the tag the extension targets.
set -euo pipefail
cd "$(dirname "$0")/thirdparty"
if [[ ! -d godot-cpp ]]; then
	git clone --depth 1 --branch godot-4.5-stable https://github.com/godotengine/godot-cpp.git
fi
echo "godot-cpp ready. Build: scons platform=macos arch=arm64 target=editor"
