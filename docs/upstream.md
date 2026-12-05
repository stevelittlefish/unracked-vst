# Upstream code

| Code | Where | Pinned to | Licence | Patches |
|---|---|---|---|---|
| DPF (with pugl) | `third_party/dpf/` | `4238e1c7` (`main`, 2025-10-23; pugl `5e2621d`) | ISC | — |
| Beads (`dsp/`, `resources.*`) | `third_party/eurorack/beads/` | eurorack `f4cfa76` | MIT | — |
| stmlib (`dsp/`, `utils/`, `stmlib.h`) | `third_party/eurorack/stmlib/` | stmlib `e3bd7c9` (2023-05-30) | MIT; checked no GPL in the copied parts | — |

Code is copied from `references/eurorack` (see
[references/README.md](../references/README.md)), not pulled in as a
submodule. Record the upstream commit when copying, and list any change
we make to copied files under Patches.

GPL files in upstream that must not be copied: `rings/test/rings_test.cc`,
`elements/test/elements_test.cc`, `elements/resources/samples.py`, `stmlib/ui/event_queue.h`. Mutable's
AVR projects are GPL too.

stmlib is a submodule of eurorack; `references/pull.sh` checks it out.
