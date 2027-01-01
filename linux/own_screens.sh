#!/bin/bash
# Lets the tests make X screens of their own, which nobody sees (linux/hands.py). Windows mounts its own screen over that folder.
# As root, once after each start of Ubuntu: wsl -d artery-linux -u root -- bash linux/own_screens.sh
if mountpoint -q /tmp/.X11-unix; then umount -l /tmp/.X11-unix; fi
mkdir -p /tmp/.X11-unix && chmod 1777 /tmp/.X11-unix
