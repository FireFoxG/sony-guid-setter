#!/bin/bash
set -u

pause_before_exit() {
  if [[ -t 0 ]]; then
    printf '\nPress Return to finish…'
    IFS= read -r answer || true
  fi
}

launcher_dir="$(cd -- "$(dirname -- "$0")" && pwd)" || exit 1
binary="$launcher_dir/sony-guid-setter"

printf 'Sony camera GUID setup\n\n'
if [[ ! -f "$binary" || ! -x "$binary" ]]; then
  printf 'Cannot find an executable sony-guid-setter next to this launcher.\n'
  printf 'Extract the whole ZIP and keep the launcher and executable together.\n'
  pause_before_exit
  exit 1
fi

printf 'Connect your Sony camera in Mass Storage USB mode.\n\n'
printf 'Enter your Mac login password if prompted; typing is not visible.\n'
printf 'The tool will ask you to type yes before sending the GUID command.\n\n'

# The universal executable selects its architecture automatically and confirms
# the write itself. The older -g/-a flags are not used by this executable.
if /usr/bin/sudo -- "$binary"; then
  result=0
else
  result=$?
  printf '\nSetup did not complete successfully. Read the message above before retrying.\n'
fi

pause_before_exit
exit "$result"
