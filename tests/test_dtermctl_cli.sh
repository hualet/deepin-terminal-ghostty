#!/bin/sh
set -eu

DTERMCTL="$1"

work_dir="$(mktemp -d)"
trap 'rm -rf "$work_dir"' EXIT

help_output="$("$DTERMCTL" --help)"
printf '%s\n' "$help_output" | grep -q "dtermctl list"
printf '%s\n' "$help_output" | grep -q "dtermctl exec --pane <pane-id> -- <command>"
printf '%s\n' "$help_output" | grep -q "current visible screen content, not full scrollback"

if "$DTERMCTL" split --pane abc >"$work_dir/split.out" 2>"$work_dir/split.err"; then
    echo "split without orientation unexpectedly succeeded" >&2
    exit 1
fi
grep -q "split requires --pane and --horizontal or --vertical" "$work_dir/split.err"

if "$DTERMCTL" send --pane abc >"$work_dir/send.out" 2>"$work_dir/send.err"; then
    echo "send without text unexpectedly succeeded" >&2
    exit 1
fi
grep -q "send requires --pane and --text" "$work_dir/send.err"

if "$DTERMCTL" exec --pane abc >"$work_dir/exec.out" 2>"$work_dir/exec.err"; then
    echo "exec without command unexpectedly succeeded" >&2
    exit 1
fi
grep -q "exec requires --pane and a command after --" "$work_dir/exec.err"

# A terminal the user has open owns the service on their session bus, so
# check the missing-service path on a bus of our own. Without
# dbus-run-session, point at a bus that does not exist instead.
if command -v dbus-run-session >/dev/null 2>&1; then
    run_without_service() { dbus-run-session -- "$@"; }
else
    run_without_service() { DBUS_SESSION_BUS_ADDRESS="unix:path=$work_dir/no-bus" "$@"; }
fi

if run_without_service "$DTERMCTL" list >"$work_dir/list.out" 2>"$work_dir/list.err"; then
    echo "list without a running service unexpectedly succeeded" >&2
    exit 1
fi
grep -q "terminal control service is unavailable" "$work_dir/list.err"
