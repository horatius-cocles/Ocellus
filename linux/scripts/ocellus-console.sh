# shellcheck shell=sh
# The console on the screen of the Pico has 60 columns and 16 rows. Installed in /etc/profile.d.
if [ "$(tty 2>/dev/null)" = /dev/ttyAMA0 ]; then
    stty cols 60 rows 16
    export TERM=xterm-color NCURSES_NO_UTF8_ACS=1
fi
