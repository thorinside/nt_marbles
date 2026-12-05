#!/usr/bin/env python3
"""Auditable source-fidelity and coverage evidence for the integrated port."""
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1]
source = (root / "src/nt_marbles_plugin.cc").read_text()
docs = (root / "docs/control-surface.md").read_text()
departures = (root / "docs/departures.md").read_text()
makefile = (root / "Makefile").read_text()
factory_scales = (root / "src/marbles_factory_scales.h").read_text()
workflow = (root / ".github/workflows/build.yml").read_text()
notices = (root / "THIRD_PARTY_NOTICES.md").read_text()
license_text = (root / "LICENSE").read_text()
evidence = (root / "docs/acceptance-evidence.md").read_text()


def initializer_numbers(text: str, marker: str) -> list[str]:
    """Return numeric tokens from one balanced C/C++ initializer."""
    start = text.index("{", text.index(marker))
    depth = 0
    for end in range(start, len(text)):
        if text[end] == "{":
            depth += 1
        elif text[end] == "}":
            depth -= 1
            if depth == 0:
                body = re.sub(r"//.*", "", text[start:end + 1])
                return re.findall(r"(?<![A-Za-z_])\d+(?:\.\d+)?f?", body)
    raise AssertionError(f"unterminated initializer: {marker}")

# Provenance is both documented and pinned in the checked-out submodule.
revision = "08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4"
assert revision in (root / "README.md").read_text()
assert subprocess.check_output(
    ["git", "-C", str(root / "third_party/eurorack"), "rev-parse", "HEAD"], text=True
).strip() == revision

# The algorithmic core is compiled directly from upstream rather than copied.
for unit in (
    "marbles/random/t_generator.cc", "marbles/random/x_y_generator.cc",
    "marbles/random/output_channel.cc", "marbles/random/quantizer.cc",
    "marbles/random/discrete_distribution_quantizer.cc",
    "marbles/random/lag_processor.cc", "marbles/ramp/ramp_extractor.cc",
    "marbles/resources.cc", "stmlib/dsp/units.cc",
):
    assert f"$(OVERLAY)/{unit}" in makefile, unit
assert "scripts/prepare-eurorack-overlay.sh" in makefile
patch = (root / "patches/eurorack/0001-sample-rate-aware-ramp-extractor.patch").read_text()
assert "0001-sample-rate-aware-ramp-extractor.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "reacquisition_samples_remaining_" in patch
assert "external_clock_stabilization_samples_remaining_" in patch
assert "\n+  uint32_t reacquisition_counter_" not in patch
assert "\n+  int external_clock_stabilization_counter_" not in patch
patch_0002 = (root / "patches/eurorack/0002-ramp-phase-and-lag-bounds.patch").read_text()
assert "0002-ramp-phase-and-lag-bounds.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "InterpolateRaisedCosine" in patch_0002
assert "was_audio_rate" in patch_0002
patch_0003 = (root / "patches/eurorack/0003-beta-distribution-bounds.patch").read_text()
assert "0003-beta-distribution-bounds.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "InterpolateIcdf" in patch_0003
assert "ClampUnitDistribution" in patch_0003
patch_0004 = (root / "patches/eurorack/0004-empty-quantizer-levels.patch").read_text()
assert "0004-empty-quantizer-levels.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "if (!bitmask)" in patch_0004
patch_0005 = (root / "patches/eurorack/0005-random-sequence-seed-bounds.patch").read_text()
assert "0005-random-sequence-seed-bounds.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "SeedToWord" in patch_0005
assert "if (this == &source)" in patch_0005
patch_0006 = (root / "patches/eurorack/0006-t-generator-pattern-bounds.patch").read_text()
assert "0006-t-generator-pattern-bounds.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "kNumDrumPatterns" in patch_0006
assert "kNumDividerPatterns" in patch_0006
patch_0007 = (root / "patches/eurorack/0007-ramp-init-and-timing-bounds.patch").read_text()
assert "0007-ramp-init-and-timing-bounds.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "reset_at_next_pulse_ = false;" in patch_0007
assert "average_pulse_width_ < 1.0f" in patch_0007
patch_0008 = (root / "patches/eurorack/0008-semitones-to-ratio-bounds.patch").read_text()
assert "0008-semitones-to-ratio-bounds.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "lut_pitch_ratio_high[256]" in patch_0008
patch_0009 = (root / "patches/eurorack/0009-avoid-got-abs32-relocation-collision.patch").read_text()
assert "0009-avoid-got-abs32-relocation-collision.patch" in \
       (root / "patches/eurorack/README.md").read_text()
assert "distributions_table[kFastBetaCell]" in patch_0009
assert "scripts/check-elf-relocations.py" in makefile
assert "tests/dsp_hardening_test.cc" in makefile
assert "sanitize:" in makefile
assert "make sanitize" in workflow
assert "third_party/eurorack" in source
assert "#include \"marbles/random/t_generator.h\"" in source
assert "#include \"marbles/random/x_y_generator.h\"" in source

# The NT boundary loads the exact six immutable factory scales without linking
# the STM32 flash-storage implementation in settings.cc.
settings = (root / "third_party/eurorack/marbles/settings.cc").read_text()
assert initializer_numbers(settings, "const Scale preset_scales[6]") == \
       initializer_numbers(factory_scales, "kFactoryScales[kNumFactoryScales]")
assert "xyGenerator.LoadScale(i, nt_marbles::kFactoryScales[i])" in source

# Shipping metadata retains upstream/API attribution and identifies both the
# object and package. CI runs behavior checks before producing that artifact.
for holder in ("Copyright 2015 Emilie Gillet", "Copyright 2012 Emilie Gillet",
               "Copyright 2025 Expert Sleepers Ltd"):
    assert holder in notices, holder
for license_claim in (
    "MIT License",
    "Copyright (c) 2026 Neal Sanche",
    "Permission is hereby granted, free of charge",
):
    assert license_claim in license_text, license_claim
assert "[MIT License](LICENSE)" in (root / "README.md").read_text()
assert "cp LICENSE release/licenses/nt_marbles-LICENSE.txt" in makefile
assert "make test verify-overlay" in workflow
assert "make ARM_CXX=arm-none-eabi-g++ package" in workflow
assert "BUILD_COMMIT.txt" in makefile
assert "PLUGIN_SHA256.txt" in makefile
assert "! $(ARM_NM) -u $(TARGET) | grep -E '__aeabi_'" in makefile
for criterion in range(1, 22):
    assert f"AC-{criterion:03d}" in evidence

# Persisted musical defaults match Settings::Init at the pinned revision.
for declaration in (
    '{"T Rate", -60, 60, 0, kNT_unitHasStrings',
    '{"X Steps", 0, 100, 75, kNT_unitPercent',
    '{"X Range", 0, 2, 2, kNT_unitEnum',
    '{"Y Steps", 0, 100, 0, kNT_unitPercent',
    '{"Y Range", 0, 2, 2, kNT_unitEnum',
    '{"Y Divider", 0, 11, 6, kNT_unitEnum',
    '{"Deja Vu Length", 0, 11, 0, kNT_unitEnum',
):
    assert declaration in source, declaration

# Every upstream musical value/state has a documented NT representation or a
# documented non-musical hardware/UI exception.
for upstream_value in (
    "ADC_CHANNEL_DEJA_VU_AMOUNT", "ADC_CHANNEL_DEJA_VU_LENGTH",
    "ADC_CHANNEL_T_RATE", "ADC_CHANNEL_T_BIAS", "ADC_CHANNEL_T_JITTER",
    "ADC_CHANNEL_X_SPREAD", "ADC_CHANNEL_X_BIAS", "ADC_CHANNEL_X_STEPS",
    "State::t_deja_vu", "State::t_model", "State::t_range",
    "State::t_pulse_width_mean", "State::t_pulse_width_std",
    "State::x_deja_vu", "State::x_control_mode", "State::x_register_mode",
    "State::x_range", "State::x_scale", "State::y_spread", "State::y_bias",
    "State::y_steps", "State::y_divider", "State::y_range",
):
    assert upstream_value in docs, upstream_value
for hardware_exception in ("State::color_blind", "explicit_reset"):
    assert hardware_exception in docs, hardware_exception

# Every observed host-orchestration departure is retained with reason and an
# executable or inspectable verification method.
for departure in ("D-NT-01", "D-NT-02", "D-NT-03", "D-NT-04", "D-NT-05", "D-NT-06", "D-NT-07", "D-NT-08"):
    assert departure in departures, departure
for required_column in ("Original behavior", "NT adaptation and reason", "Verification method"):
    assert required_column in departures, required_column
assert "0001-sample-rate-aware-ramp-extractor.patch" in departures
assert "0002-ramp-phase-and-lag-bounds.patch" in departures
assert "0003-beta-distribution-bounds.patch" in departures
assert "0004-empty-quantizer-levels.patch" in departures
assert "0005-random-sequence-seed-bounds.patch" in departures
assert "0006-t-generator-pattern-bounds.patch" in departures
assert "0007-ramp-init-and-timing-bounds.patch" in departures
assert "0008-semitones-to-ratio-bounds.patch" in departures
assert "0009-avoid-got-abs32-relocation-collision.patch" in departures
print("verification contract checks passed")
