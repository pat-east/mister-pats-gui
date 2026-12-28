# Developer guide

The everyday commands, run from the repository root.

| Command | What it does |
|---|---|
| `tools/check.sh` | all tests on the development machine; single steps: `tools/check.sh app layout` (`tests app layout api arm`) |
| `tools/dev-deploy.sh` | build, copy to the MiSTer, restart the GUI without reboot |
| `tools/device.sh status\|log\|crash\|shot\|font` | look at the MiSTer; reads only |
| `tools/powercut-test.sh [CUTS]` | the database's power cut test; you pull the plug when it says so |
| `tools/api-test.sh [URL TOKEN]` | the companion project's API tests, against a service on this machine or, with URL and token, against the MiSTer |

## Notes

- **Output:** `check.sh` prints one line per step. On a failure it shows the relevant lines; the full log is in `build/check/`.
- **Device:** the scripts use `root@192.168.64.163`; set `DEVICE=root@host` for another one.
- **Deploy:** `dev-deploy.sh` replaces the library of the installed version and the backup scripts. It changes nothing while a core is running. A new version
  number, loader or MiSTer program needs `tools/deploy.sh`, which reboots.
- **Screen:** `tools/device.sh shot` writes `build/device-shot.png`.
- **Layout check:** `tools/device.sh font` once, so pages are measured in the device's font. `src/app/tests/layout.sh --update` accepts the current findings
  as known (`src/app/tests/README.md`).
- **API tests:** they live in `../mister-pats-companion/src` (Node.js, `node:test`) and only read.
