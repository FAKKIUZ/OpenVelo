# Performance probes

`perf-probes.patch` adds log lines (INFO, tag `PERF`) to a development build. It is not part of the firmware for users.

What it logs:

- `ui_port.c`: the slowest `lv_timer_handler` and how many calls took more than 30 ms, every 5 s.
- `mapview.c`: the map render time (read, draw, fill) and how long `refresh_cb` waits on the map mutex before its `s_busy` test (over 20 ms).
- `main.c`: the free stack of the main tasks, every 5 s, next to the existing heap log.

Use:

```sh
git apply tools/perf/perf-probes.patch      # add the probes
DEV=1 tools/app_build/run.sh                # development build in build/app-dev/ (console and screen copy too)
git apply -R tools/perf/perf-probes.patch   # remove them again
make perf-patch-check                       # does the patch still apply to the current sources?
```

A build with the probes is not a release: never publish or install it as one. Numbers it prints are measured on the
device only when the build is flashed there; every write to the device needs the owner's explicit OK
(see `docs/architecture/device-safety-and-recovery.md`).

If `make perf-patch-check` fails, the code around the probes changed: add the probe lines by hand to the current
sources, then regenerate the patch with `git diff -- app/main > tools/perf/perf-probes.patch`. Do that only when the
probes are the only uncommitted change in `app/main` (commit or stash the rest first), or the patch would carry it too.
`make perf-patch-check` is not part of `make test` or `make check`: run it when you want the probes.
