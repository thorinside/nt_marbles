# Behavioral departures

This register compares `src/nt_marbles_plugin.cc` with the pinned upstream
`marbles/marbles.cc` orchestration at
`08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`. The generator implementation
files themselves remain upstream source; the entries below are explicit NT
boundary adaptations, not hidden changes to that source.

| ID | Original behavior | NT adaptation and reason | Verification method |
| --- | --- | --- | --- |
| D-NT-01 | Marbles reads calibrated panel pots and attenuverted CV inputs through its ADC/CV-reader layer. | NT primary, secondary, and Deja Vu values are normal host-mappable parameters, scaled at the boundary. The physical calibration and per-input attenuverter layer is not reproduced because the NT host owns parameter/CV mapping. | Inspect `step()` setters and the complete parameter table in `docs/control-surface.md`; run `make test`. |
| D-NT-02 | In register mode, Marbles captures the filtered live X CV input; its value is also affected by the physical X-spread attenuverter. | `X Register CV` is an independently routable NT signal input. It converts −5…+5 V to the original 0…1 range and uses the pinned Marbles note filter. Ordinary X Spread modulation remains host-mapped, replacing the panel's dedicated attenuverter. | Inspect `kXRegisterCvRoute`, `RegisterValueFromVolts`, `NoteFilter`, and `x.register_value` in `step()`; run `tests/host_boundary_test.cc` and `tests/routing_contract_test.py`. |
| D-NT-03 | The physical `explicit_reset` preference enables section resets from the Jitter and Steps hidden-gate inputs. | A rising NT `Reset` signal resets both generators directly. This is required by the approved actual-reset route and is explicit rather than retaining a hidden-panel gesture. | Inspect `didReset` and both `Process` calls in `step()`; run `tests/routing_contract_test.py`. |
| D-NT-04 | The physical X clock input can self-patch-detect individual T outputs, selecting T1, T2, or T3 as its internal source. | `X Clock` is independently routable. When disconnected it uses Marbles' `T1_T2_T3` normalled source; when connected it is external. Individual self-patch source detection is not reproduced because NT routes have no equivalent self-patch observation. | Inspect the `xClockSource` branch in `step()` and the routing table; run `tests/routing_contract_test.py`. |
| D-NT-05 | Hardware gate outputs are delayed by the STM gate-output driver, and Marbles starts its RNG with seed `1`. | NT writes immediate 0 V/5 V gate signals because the NT host provides float buses rather than the original STM gate driver. The original seed `1` is retained. | Compare the upstream output loop and `random_generator.Init(1)` with `step()`/`construct()`; run `make inspect`. |
| D-NT-06 | Marbles persists calibration, six editable factory scales, `color_blind`, and `explicit_reset` in its hardware settings UI; the Deja Vu knob has a physical center deadband, and rapidly double-pressing its buttons recaptures/reseeds a loop. | NT loads the exact six pinned factory scales and exposes their selection as host state, but does not reproduce scale recording, hardware calibration, the hardware reset preference, or the double-press performance gesture. Explicit text replaces LEDs and exposes **Super-lock** as a named state; a right-encoder press always performs the approved Off → Amount → Super-lock cycle. | Compare `settings.cc`, `settings.h`, `marbles.cc`, the official manual, and the parameter/control tables; run `tests/control_surface_test.py`, `tests/verification_contract_test.py`, and `tests/persistence_contract_test.py`. |
| D-NT-07 | X Steps is a physical pot, so upstream `Settings::Init` has no stored power-on position; at the midpoint Marbles passes unquantized continuous random voltage. | A new NT instance defaults X Steps to 75%, making the selected factory scale active and audible. The live X screen shows both the scale name and Steps value; 50% remains available for the original unquantized midpoint. | Run the real plugin integration test, which asserts the 75% default and proves output pitch classes belong to the selected C major and Pelog factory tables. |
| D-NT-08 | Both official manuals say Y defaults to X2 ÷16, while final firmware initializes `y_divider` to 128 and its twelve-way lookup selects ÷8. | NT follows the final pinned implementation and defaults to the explicitly displayed 1/8 ratio. The source/manual conflict is recorded rather than silently choosing one account. | Compare the official printed/web manuals with `Settings::Init`, `y_divider_ratios`, and the real parameter-default/enum tests. |

The compatibility overlay contains nine non-musical portability/safety
corrections: `0001-sample-rate-aware-ramp-extractor.patch` converts the
extractor's fixed 32 kHz time constants and the original
register-reacquisition/X-clock call counters to elapsed samples at the active
rate, `0002-ramp-phase-and-lag-bounds.patch` normalizes `RampExtractor`
phase and transition state at audio-rate mode changes and bounds-checks
`LagProcessor` raised-cosine table interpolation (including the final table
endpoint), `0003-beta-distribution-bounds.patch` bounds-checks
`BetaDistributionSample` and `FastBetaDistributionSample` inputs and 129-entry
ICDF sub-table interpolation at exact endpoints without altering interior
distribution values, `0004-empty-quantizer-levels.patch` falls back empty
higher-threshold quantizer bitmasks (such as Y's default zero-weight scale) to
degree 0 instead of reading `voltage_[255]` and rejects non-positive scale
metadata, `0005-random-sequence-seed-bounds.patch` saturates `RandomSequence`
`SeedToWord` conversions below `2^32`, bounds random-jump `step_` to
`[0, length_ - 1]`, and guards self-`Clone()` against overlapping `std::copy`,
`0006-t-generator-pattern-bounds.patch` bounds `TGenerator` `drum_patterns`,
`divider_patterns`, and `lut_logit` indices when float32 uniform draws round to
`1.0f`, `0007-ramp-init-and-timing-bounds.patch` initializes
`RampDivider::reset_at_next_pulse_`, guards `RampExtractor` duration counters
and falling-edge pulse-width division, and saturates `SlaveRamp::pulse_length_`,
and `0008-semitones-to-ratio-bounds.patch` aligns `lut_pitch_ratio_high/low`
declarations to their 256-entry definitions and bounds-checks `SemitonesToRatio`
and `SemitonesToRatioSafe`, and `0009-avoid-got-abs32-relocation-collision.patch`
routes `FastBetaDistributionSample` through `distributions_table` and drops the
unused `lookup_table_table` array so no symbol mixes `R_ARM_GOT_BREL` and
`R_ARM_ABS32` relocations (avoiding a disting NT on-device ELF loader defect
that corrupted `distributions_table[43]` whenever `X Spread < 50%`). None alters
the musical model or normal divided-clock semantics.
Normal builds patch a staging copy; `make verify-overlay` also proves the
ordered patch series applies/removes cleanly against the pinned checkout.
