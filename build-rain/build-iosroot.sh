#!/bin/bash
# rain: build the iOS 16.7.16 (iPhone X) root image for userdata, as in README step 2.
# Then finish-iosroot.sh: fsck until clean, root tweaks, fsck again, sparse image, checksum.
# Run from the ios-topaz folder:  sudo bash build-rain/build-iosroot.sh
# Do not open the image in a file manager while any of these scripts run (see lib-fsck.sh).
set -euo pipefail
cd "$(dirname "$0")/.."
I=research/ipsw
out=$I/ios16-root.img

bash tools/mkiosroot.sh $I/OS.dmg $I/SystemOS.dmg $I/AppOS.dmg "$out" 16G
exec bash build-rain/finish-iosroot.sh
