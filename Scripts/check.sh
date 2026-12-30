#!/usr/bin/env bash
# The one check: the rule for AI agents, the engine and its tests. GitHub and the push guard run exactly this.
# It needs Python, CMake and a C++ compiler, but no Unreal. The plugin itself is only built and tried by hand.
set -euo pipefail
cd "$(dirname "$0")/.."
# Lint the workflows and shell scripts where the tools are installed.
if command -v actionlint >/dev/null; then actionlint; fi
if command -v shellcheck >/dev/null; then shellcheck Scripts/check.sh .githooks/pre-push; fi
"$(command -v python3 || command -v python)" Tests/AgentRule/check.py
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
