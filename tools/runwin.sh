#!/bin/bash
# runwin.sh <job.sh> [wait_seconds]: runs a bash script on the Windows side through the build watcher
# (build/claude-build-watch.bat, started by hand on Windows: it waits for build/claude-request.txt and runs
# build/claude-build.sh, which in "cmdscript" mode runs build/claude-cmd.sh).
# The job is copied to build/claude-job.sh (the watcher's Git Bash cannot see the VM's files) and runs with the
# repository as the working directory. Waits until build/claude-build.done appears (default 170 s; 0 = don't
# wait). Needs delete permission in the repository (the done marker and the request are removed).
# Output of the job: build/claude-build.log (printed at the end when waited for).
R="$HOME/mnt/GeneralsGameCode"; B="$R/build"
JOB="$1"; WAIT="${2:-170}"
[ -f "$JOB" ] || { echo "runwin: no job $JOB"; exit 2; }
# one job at a time: the watcher's bash reads its job file as it runs, so a new job must not replace a running one
# (RUNWIN_WAIT_BUSY=<seconds>, default 0: how long to wait for a running job to end first)
if [ ! -f "$B/claude-build.done" ]; then
  for i in $(seq 1 "${RUNWIN_WAIT_BUSY:-0}"); do [ -f "$B/claude-build.done" ] && break; sleep 1; done
  [ -f "$B/claude-build.done" ] || { echo "runwin: busy (a job is running; build/claude-build.done is missing)"; exit 4; }
fi
cp -f "$JOB" "$B/claude-job.sh"
printf 'cd "$(dirname "$0")/.."\nbash build/claude-job.sh\necho "job exit $?"\n' > "$B/claude-cmd.sh"
echo cmdscript > "$B/claude-mode.txt"
rm -f "$B/claude-build.done" || { echo "runwin: cannot delete claude-build.done (no delete permission?)"; exit 3; }
date +%s > "$B/claude-request.txt"
[ "$WAIT" = 0 ] && { echo "runwin: started"; exit 0; }
for i in $(seq 1 "$WAIT"); do
  [ -f "$B/claude-build.done" ] && { tr -d '\r' < "$B/claude-build.log" | tail -n "${RUNWIN_TAIL:-40}"; exit 0; }
  sleep 1
done
echo "runwin: still running after $WAIT s (watcher not running, or a long job)"; exit 1
