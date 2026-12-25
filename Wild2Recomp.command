#!/bin/bash
# Double-click to open the builder.
cd "$(dirname "$0")" || exit 1
if ! xcode-select -p >/dev/null 2>&1; then
    echo "macOS will now ask to install the Command Line Tools. When it finishes, open this file again."
    xcode-select --install
    exit 1
fi
exec /usr/bin/python3 builder/app.py
