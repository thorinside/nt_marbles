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

`0003-beta-distribution-bounds.patch` clamps `BetaDistributionSample` and
`FastBetaDistributionSample` inputs to `[0, 1]` and keeps 129-entry ICDF
sub-table interpolation bounds-safe at endpoints (including `uniform == 1.0f`,
where `(1.0f - 0.95f) * 20.0f` rounds above `1.0f` in float32 and previously
read one float past `dist_icdf_*[386]`).

`0004-empty-quantizer-levels.patch` rejects invalid/non-positive scale degrees
or base intervals in `Quantizer::Init` and falls back empty higher-threshold
bitmasks (such as the default one-degree zero-weight Y scale) to degree 0
instead of leaving the sentinel `first = 0xff` index that read `voltage_[255]`.

`0005-random-sequence-seed-bounds.patch` saturates `RandomSequence` float-to-
`uint32_t` seed conversions (`SeedToWord`) so a recorded `1.0f` endpoint does
not overflow `uint32_t` (`2^32`), clamps random-jump `step_` to `[0, length_ - 1]`
when `GetFloat()` rounds to `1.0f`, and short-circuits self-`Clone()` to avoid
overlapping `std::copy` UB when leaving external-clock register mode.

`0006-t-generator-pattern-bounds.patch` clamps `TGenerator` pattern and lookup
indices (`drum_patterns[18]`, `divider_patterns[17]`, and `lut_logit[257]`) so
uniform draws that round to `1.0f` in float32 (the top 128 `uint32_t` words)
cannot read past the end of those tables at `bias == 0.0f` or `1.0f`.

`0007-ramp-init-and-timing-bounds.patch` initializes `RampDivider::reset_at_next_pulse_`
in `Init()` (preventing invalid-`bool` UB and spurious resets on non-zeroed SRAM),
saturates `RampExtractor` pulse duration counters against 32-bit wraparound and
guards its falling-edge pulse-width division against `pw >= 1.0f` or `on_duration == 0`,
and saturates `SlaveRamp::pulse_length_` against signed `int` overflow.

`0008-semitones-to-ratio-bounds.patch` fixes the `lut_pitch_ratio_high/low`
`[257]` vs `[256]` declaration mismatch in `stmlib/dsp/units.h` and bounds-checks
`SemitonesToRatio` and `SemitonesToRatioSafe` against out-of-range and non-finite
inputs.

`0009-avoid-got-abs32-relocation-collision.patch` routes
`FastBetaDistributionSample` through `distributions_table[43]` (the same
`dist_icdf_4_3` table) and removes the unused `lookup_table_table` pointer array
so no symbol carries both an `R_ARM_GOT_BREL` code relocation and an
`R_ARM_ABS32` data relocation. On the disting NT on-device ELF loader, that
combination overwrote `distributions_table[43]` with the symbol's GOT offset,
causing `X Spread < 50%` to read bogus floats and emit `+2.147e9 V` onto X CV
outputs.

`scripts/prepare-eurorack-overlay.sh` copies the required upstream trees under
`build/eurorack-overlay/` and applies this ordered patch set there. Normal
builds compile that staging copy, so `third_party/eurorack` remains read-only
and clean.
