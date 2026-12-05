# Reference projects

Other projects' repositories, kept here to read rather than to depend on.
They are **cloned and gitignored**: nothing in this folder is part of
Mutabubble, and the build never reads from it.

```sh
./pull.sh      # clone anything missing, pull anything present
```

| Repository | Why it's here |
|---|---|
| [eurorack](https://github.com/pichenettes/eurorack) | Mutable Instruments' source by Émilie Gillet. The DSP every plugin is based on: `beads/`, `clouds/`, `rings/`, `elements/`, and `stmlib/` under them. MIT, except a few GPL test files and scripts (see [docs/upstream.md](../docs/upstream.md)) |
| [AudibleInstruments](https://github.com/VCVRack/AudibleInstruments) | VCV Rack's ports of the same modules: prior art for running this DSP outside the hardware (sample rates, buffer sizes, parameter mapping) |
