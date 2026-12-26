# Control Center edit-mode check (RC_JOBS=darwin/userland/rc.jobs.cc root26-darwin.sh): unlock the lock screen, dismiss
# the shader cache alert (Hide), open Control Center, long-press its background into edit mode, leave it for the screenshot
/hakios/bin/rwtouch wait 45 swipe 0.5 0.985 0.5 0.3 200 wait 5
/hakios/bin/rwtouch tap 0.678 0.38 wait 2
/hakios/bin/rwtouch swipe 0.92 0.01 0.92 0.55 300 wait 4
/hakios/bin/rwtouch hold 0.5 0.75 1200 wait 4
echo cc-done
