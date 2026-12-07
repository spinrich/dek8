#!/bin/sh
# Double-click to start the Dek8 MIDI bridge (macOS).
# First time: open Terminal, type "sh " (with a space), drag this file in, press Return.
cd "$(dirname "$0")" || exit 1
chmod +x "$0" 2>/dev/null   # so double-clicking works next time

# 1. find adb: platform-tools next to this file, then the usual install places
ADB=""
for a in "./platform-tools/adb" "$(command -v adb 2>/dev/null)" /opt/homebrew/bin/adb /usr/local/bin/adb \
         "$HOME/Library/Android/sdk/platform-tools/adb"; do
    if [ -n "$a" ] && [ -x "$a" ]; then ADB="$a"; break; fi
done
if [ -z "$ADB" ] && [ -f "./platform-tools/adb" ]; then
    chmod +x ./platform-tools/adb && ADB="./platform-tools/adb"
fi
if [ -z "$ADB" ]; then
    echo "Can't find adb."
    echo "Download Google's 'SDK Platform-Tools for Mac', unzip it, and put the"
    echo "platform-tools folder inside this folder: $(pwd)"
    echo; printf "Press Return to close. "; read -r _; exit 1
fi
# a downloaded adb is quarantined by macOS; clear that so it can run
xattr -dr com.apple.quarantine ./platform-tools 2>/dev/null

# 2. build the bridge the first time (or after it changes)
if [ ! -x ./dek8-bridge ] || [ ./dek8-bridge.cpp -nt ./dek8-bridge ]; then
    if ! xcode-select -p >/dev/null 2>&1; then
        echo "The bridge needs Apple's free Command Line Tools to build (one time only)."
        echo "An install window will open now. When it has finished, run this again."
        xcode-select --install
        echo; printf "Press Return to close. "; read -r _; exit 1
    fi
    echo "Building the bridge (first run only)..."
    clang++ -std=c++17 -O2 -o dek8-bridge dek8-bridge.cpp \
        -framework CoreMIDI -framework CoreFoundation || {
        echo "Build failed - copy the messages above and send them over."
        echo; printf "Press Return to close. "; read -r _; exit 1
    }
fi

# 3. run it (Ctrl-C or closing the window stops it)
exec ./dek8-bridge "$ADB"
