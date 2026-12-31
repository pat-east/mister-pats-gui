# Developer guide

The everyday commands, run from the repository root.

`tools/` holds the scripts a user of the GUI may need; everything for development is in `tools/dev/` (owner, 2026-12-30). `tools/install-update.sh`, `backup-mister-pat.sh` and `restore-mister-pat.sh` are downloaded by their GitHub path and must not move.

| Command | What it does |
|---|---|
| `tools/dev/check.sh` | all tests on the development machine; single steps: `tools/dev/check.sh app layout` (`yaml tests app layout api arm`); after a change to a YAML file at least `yaml` |
| `tools/dev/dev-deploy.sh` | build, copy to the MiSTer, restart the GUI without reboot |
| `tools/dev/device.sh status\|log\|crash\|shot\|font` | look at the MiSTer; reads only |
| `tools/dev/powercut-test.sh [CUTS]` | the database's power cut test; you pull the plug when it says so |
| `tools/dev/api-test.sh [URL TOKEN]` | the companion project's API tests, against a service on this machine or, with URL and token, against the MiSTer |

## Notes

- **Output:** `check.sh` prints one line per step. On a failure it shows the relevant lines; the full log is in `build/check/`.
- **Device:** the scripts use `root@192.168.64.163`; set `DEVICE=root@host` for another one.
- **Deploy:** `dev-deploy.sh` replaces the library of the installed version and the backup scripts. It changes nothing while a core is running. A new version
  number, loader or MiSTer program needs `tools/dev/deploy.sh`, which reboots.
- **Screen:** `tools/dev/device.sh shot` writes `build/device-shot.png`.
- **Layout check:** `tools/dev/device.sh font` once, so pages are measured in the device's font. `src/app/tests/layout.sh --update` accepts the current findings
  as known (`src/app/tests/README.md`).
- **API tests:** they live in `../mister-pats-companion/src` (Node.js, `node:test`) and only read.
