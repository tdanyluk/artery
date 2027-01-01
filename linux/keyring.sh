#!/bin/bash
# In Ubuntu as the user of the tests, once: a keyring that is open, as after signing in to a desktop. Without one GNOME asks
# for a password of a new keyring, and who closes the window waits for the answer.
set -e
to=~/.local/share/keyrings; mkdir -p -m 700 $to
[ -e $to/default ] && { echo 'there is a keyring'; exit 0; }
printf '[keyring]\ndisplay-name=Tests\nctime=0\nmtime=0\nlock-on-idle=false\nlock-after=false\n' > $to/Tests.keyring
printf Tests > $to/default; chmod 600 $to/*
pkill -u "$(id -u)" gcr-prompter || true; pkill -u "$(id -u)" gnome-keyring || true
echo test | timeout 10 secret-tool store --label=test use artery-test && timeout 10 secret-tool lookup use artery-test && secret-tool clear use artery-test
