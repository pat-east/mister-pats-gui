# src/app/tests/

## Layout rules (`tests/layout.sh`)

```sh
tools/dev/check.sh layout                 # from the repository root
tests/layout.sh --only wifi           # only the cases whose name contains "wifi"
tests/layout.sh --update              # accept the current findings as known
```

Every page is laid out in Full HD (also pseudo-language and text 130 %), CRT 480p and CRT 240p, with the device's font when
`tools/dev/device.sh font` has fetched it. Findings: `overlap`, `cut`, `elided` (text shortened with "..."). No pictures are stored or
compared; a finding that is not in `tests/layout-known.txt` fails the run. The known list is not reviewed: it also holds real defects.
How a page looks is checked on the device (`tools/dev/device.sh shot`).

## Flow tests (`make -C src/app test`)

Behaviour, not pixels: every converted Settings flow is driven by scripted key sequences against the sample services and the
test asserts the page it is on, its hints and result, and which service calls were made and how often. A case runs in its own
process (fork), so a crash or `abort()` fails that case and the rest still run.

```sh
make -C src/app test                              # build app-test and run everything (about 10 s)
make -C src/app test TARGS="wifi_ scan_"          # only the cases whose name contains one of the words
build/app-test --list                             # the case names
build/app-test --no-fork wifi_success_secured     # in this process (lldb)
TT_WALKS=500 TT_LENGTH=80 build/app-test generic_monkey   # a long random search (about 2 minutes), the default is 40 x 45 steps
```

Output per case: `PASS|FAIL|CRASH name (n checks)`; a failed check prints the file and line, the condition and the key
sequence that led there (`<open ...>` opens a flow, `[key=value]` is a sample state, `~2.5s` a wait). `KNOWN BUG` lines are bugs that
are found, reported and not fixed yet: they do not fail the run; when the bug is fixed the line turns into `NOTE ... known bug now
fixed` and the `KNOWN_BUG(...)` line is deleted. Exit code 1 when a case failed.

**Files**

| File | What |
| --- | --- |
| `Test.h`, `TestMain.cpp` | the framework: `TEST(name)`, `CHECK`, `CHECK_EQ`, `CHECK_MSG`, `KNOWN_BUG`; the fork runner |
| `Rig.h`, `Rig.cpp` | the rig: a `SettingsTab` on the `SampleLibrary` and the sample services; `keys("a,down,wait2.5,b")`, `wait(s)`, `set("system.wifi","none")`, `open(category, rowId)` (a row's A), `openPage("controllers/wizard")` (a `--list-pages` id); questions `id()`, `kind()`, `title()`, `hintLine()`, `hasHint()`, `result()`, `calls("wifi.rollback")`; `draw()` draws the tab with the built-in face (a crash shows up) |
| `Generic.h`, `Generic.cpp` | the rules every page keeps (`checkPage`: hints, closed vocabulary, Busy lists B Cancel, Result complete, `draw()` does not crash), `escapeWithB` (B leaves from anywhere), the vocabulary |
| `Flows.cpp` | the list of flows (`FlowSpec`: how it opens, which sample states change its paths, its own rules: Wi-Fi rollback once, `libraryTaskClosed` once per visit, nothing left running after the GUI closes, raw input follows the capture page) |
| `GenericTests.cpp` | `generic_every_listed_page` (every `--list-pages` id), `generic_monkey/<flow>` (seeded random walk), `generic_escape_from_start/<flow>` |
| `FirstRunTests.cpp` | the first start (Welcome, Jump Start, covers, Overview) through `Rig::openFirstRun()`, which drives the shell's `State` |
| `LibraryTests.cpp` `WifiTests.cpp` `SystemTests.cpp` `UpdatesTests.cpp` `ControllersTests.cpp` | the scripted flows |

**Add a case.** A flow change that alters a path, a hint or a service call gets a case in the file of its area:

```cpp
TEST(reboot_failure) {
    Rig r;
    r.set("system.reboot", "fails");              // a sample state, as `app-render --set` takes it
    r.open("system", "system.reboot");            // the row's A
    r.keys("a");
    CHECK_EQ(r.id(), int(kRebootFailed));         // the wizard page id (copy the flow's enum, it is the contract)
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    r.set("system.reboot", "ok");
    r.keys("a,a");
    CHECK_EQ(r.calls("reboot"), 2);               // the sample services count what was called
    CHECK(!r.active());
}
```

**Add a flow to the generic tests.** One `FlowSpec` in `Flows.cpp`: `open` (how the row opens it), the sample states the walk may
flip (`twiddles`), the keys it presses, and an optional `watch` (called before and after every key and frame) and `atEnd` (after the
GUI closed). A new page id of a category appears in `generic_every_listed_page` by itself (it comes from `pageIds()`).
A new sample state that a flow needs to be reachable goes to the sample service, not to the test.

**The rules in the generic tests** (each is a `CHECK` with the key sequence in its message): the page does not crash when drawn;
hints are not empty (a Busy page that cannot be cancelled has none) and every word is from the closed vocabulary of
`docs/components/Hints.md` (the list is in `Generic.cpp`; the Start key may name its own action; a word outside that fails unless it
is in `knownVocabularyDeviations()`); a Busy page that can be cancelled lists `B Cancel` and one that cannot lists no B; a Step page
that cannot continue gives its reason and lists no continue key; a Result has a headline, says what changed, an Error says what to do
next, and A is `Try again` exactly when it has a retry page (else `A/B Done`); at most `N = 14` B presses empty the stack, a
non-cancellable Busy page ends by itself, a Capture page that ignores B names its way out (hold Start); B on a Step page moves
to another page or leaves; after the GUI closes no page is open, no task runs, the pad is not captured, no Wi-Fi test is active.

**What it does not cover**: pixels and layout (that is the layout check and the device), the real services (the sample services are fakes: the device
adapters in `src/host/bridge/` are not exercised), timing on the device, the toast text (no shell), the first-level rows, flows
that are not wizards (Info, Manage Consoles, the input test and dead-zone pages are only opened, drawn and left), Classic itself
(the equivalence of function with Classic is checked by reading the code, see `PARITY-settings.md`).
