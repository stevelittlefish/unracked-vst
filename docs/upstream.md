# Upstream code

| Code | Where | Pinned to | Licence | Patches |
|---|---|---|---|---|
| Beads + stmlib | `third_party/eurorack/` (not copied yet) | `f4cfa76` | MIT (checked: no GPL in `beads/` or `stmlib/`) | — |

Code is copied from `references/eurorack` (see
[references/README.md](../references/README.md)), not pulled in as a
submodule. Record the upstream commit when copying, and list any change
we make to copied files under Patches.

GPL files in upstream that must not be copied: `rings/test/rings_test.cc`,
`elements/test/elements_test.cc`, `elements/resources/samples.py`.
