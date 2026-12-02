Patches in this directory are ordered and numbered. The apply/remove scripts
verify that they round-trip against the exact clean pinned revision.

`0001-sample-rate-aware-ramp-extractor.patch` converts the pinned extractor's
32 kHz time constants into sample-rate-aware values and threads the active
sample rate through its initialization. It also converts register reacquisition
and X external-clock stabilization from call counters to elapsed-sample
windows, so small host blocks cannot shorten them. The host adapter preserves
the fractional original control cadence continuously across host calls.

`0002-ramp-phase-and-lag-bounds.patch` normalizes `RampExtractor` phase and
transition state across audio-rate mode changes (including long-pause recovery)
without altering normal divided-clock semantics, and keeps `LagProcessor`
raised-cosine table interpolation bounds-safe while selecting exact first/final
table endpoints without reading past the final entry.

`scripts/prepare-eurorack-overlay.sh` copies the required upstream trees under
`build/eurorack-overlay/` and applies this ordered patch set there. Normal
builds compile that staging copy, so `third_party/eurorack` remains read-only
and clean.
