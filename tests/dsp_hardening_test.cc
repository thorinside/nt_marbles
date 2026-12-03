#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include "marbles/ramp/ramp_extractor.h"
#include "marbles/random/distributions.h"
#include "marbles/random/lag_processor.h"
#include "marbles/resources.h"

namespace {

bool Near(float actual, float expected, float tolerance = 1e-6f) {
  return std::fabs(actual - expected) <= tolerance;
}

std::vector<stmlib::GateFlags> MakeClockBlock(
    float sample_rate,
    float hz,
    int num_pulses,
    stmlib::GateFlags* previous_flags) {
  const int period = static_cast<int>(sample_rate / hz + 0.5f);
  const int high_samples = period / 2;
  std::vector<stmlib::GateFlags> flags(static_cast<size_t>(period * num_pulses));
  for (int p = 0; p < num_pulses; ++p) {
    for (int i = 0; i < period; ++i) {
      const bool high = i < high_samples;
      *previous_flags = stmlib::ExtractGateFlags(*previous_flags, high);
      flags[static_cast<size_t>(p * period + i)] = *previous_flags;
    }
  }
  return flags;
}

void AssertAllInUnitHalfOpen(const std::vector<float>& ramp) {
  for (float sample : ramp) {
    assert(std::isfinite(sample));
    assert(sample >= 0.0f && sample < 1.0f);
  }
}

int CountRampWraps(const std::vector<float>& ramp, float* previous) {
  int wraps = 0;
  for (float sample : ramp) {
    if (sample < *previous - 0.5f) {
      ++wraps;
    }
    *previous = sample;
  }
  return wraps;
}

void TestRampExtractorDividedClockSemantics() {
  const float sample_rate = 48000.0f;
  marbles::RampExtractor extractor;
  extractor.Init(1000.0f / sample_rate, sample_rate);

  const marbles::Ratio ratio = {1, 4};
  stmlib::GateFlags prev_flags = stmlib::GATE_FLAG_LOW;
  bool reset = false;

  // Prime with 4 slow pulses (20 Hz).
  std::vector<stmlib::GateFlags> prime = MakeClockBlock(
      sample_rate, 20.0f, 4, &prev_flags);
  std::vector<float> prime_ramp(prime.size(), 0.0f);
  extractor.Process(ratio, true, &reset, prime.data(), prime_ramp.data(), prime.size());
  AssertAllInUnitHalfOpen(prime_ramp);

  // Over 16 subsequent slow pulses at 1/4 division, expect 4 output cycles.
  std::vector<stmlib::GateFlags> steady = MakeClockBlock(
      sample_rate, 20.0f, 16, &prev_flags);
  std::vector<float> steady_ramp(steady.size(), 0.0f);
  extractor.Process(ratio, true, &reset, steady.data(), steady_ramp.data(), steady.size());
  AssertAllInUnitHalfOpen(steady_ramp);

  float previous = prime_ramp.back();
  const int wraps = CountRampWraps(steady_ramp, &previous);
  assert(wraps == 4);
}

void TestRampExtractorModeTransitionsDivided(
    float sample_rate,
    marbles::Ratio initial_ratio,
    marbles::Ratio return_ratio) {
  marbles::RampExtractor extractor;
  extractor.Init(1000.0f / sample_rate, sample_rate);

  stmlib::GateFlags prev_flags = stmlib::GATE_FLAG_LOW;
  bool reset = false;

  // Run slow divided pulses so train_phase_ advances past 1.0 (mid-cycle).
  const int slow_pulses = initial_ratio.q + (initial_ratio.q / 2);
  std::vector<stmlib::GateFlags> slow_in = MakeClockBlock(
      sample_rate, 20.0f, slow_pulses, &prev_flags);
  std::vector<float> slow_ramp(slow_in.size(), 0.0f);
  extractor.Process(
      initial_ratio, true, &reset, slow_in.data(), slow_ramp.data(), slow_in.size());
  AssertAllInUnitHalfOpen(slow_ramp);
  const float phase_before_audio = slow_ramp.back();
  assert(phase_before_audio > 0.1f && phase_before_audio < 0.95f);

  // Transition into ordinary audio-rate clocking (160 Hz).
  const float audio_hz = 160.0f;
  std::vector<stmlib::GateFlags> audio_in = MakeClockBlock(
      sample_rate, audio_hz, 24, &prev_flags);
  std::vector<float> audio_ramp(audio_in.size(), 0.0f);
  extractor.Process(
      initial_ratio, true, &reset, audio_in.data(), audio_ramp.data(), audio_in.size());
  AssertAllInUnitHalfOpen(audio_ramp);

  // Check phase continuity at the 3rd audio-rate rising edge (mode switch).
  const int audio_period = static_cast<int>(sample_rate / audio_hz + 0.5f);
  const size_t switch_edge = static_cast<size_t>(2 * audio_period);
  assert(switch_edge > 0 && switch_edge < audio_ramp.size());
  float delta_at_switch = audio_ramp[switch_edge] - audio_ramp[switch_edge - 1];
  if (delta_at_switch < 0.0f) {
    delta_at_switch += 1.0f;
  }
  assert(delta_at_switch >= 0.0f && delta_at_switch < 0.05f);

  // Verify settled audio-rate phase slope matches (audio_hz * ratio) / sample_rate.
  const float expected_step =
      (audio_hz * initial_ratio.to_float()) / sample_rate;
  const size_t probe = audio_ramp.size() - 2;
  float measured_step = audio_ramp[probe + 1] - audio_ramp[probe];
  if (measured_step < 0.0f) {
    measured_step += 1.0f;
  }
  assert(Near(measured_step, expected_step, expected_step * 0.05f + 1e-5f));

  // Transition back to slow mode (20 Hz), optionally with a new divided ratio.
  // The first slow pulse establishes a slow inter-pulse interval; the rising
  // edge at the start of slow_back_2 is the exact true -> false mode transition.
  std::vector<stmlib::GateFlags> slow_back_1 = MakeClockBlock(
      sample_rate, 20.0f, 1, &prev_flags);
  std::vector<float> slow_back_1_ramp(slow_back_1.size(), 0.0f);
  extractor.Process(
      return_ratio, true, &reset,
      slow_back_1.data(), slow_back_1_ramp.data(), slow_back_1.size());
  AssertAllInUnitHalfOpen(slow_back_1_ramp);

  std::vector<stmlib::GateFlags> slow_back_2 = MakeClockBlock(
      sample_rate, 20.0f, 1, &prev_flags);
  std::vector<float> slow_back_2_ramp(slow_back_2.size(), 0.0f);
  extractor.Process(
      return_ratio, true, &reset,
      slow_back_2.data(), slow_back_2_ramp.data(), slow_back_2.size());
  AssertAllInUnitHalfOpen(slow_back_2_ramp);

  // With always_ramp_to_maximum, the first sample on the true -> false edge
  // continues forward through the current cycle rather than dropping toward 0.
  const float phase_before_slow = slow_back_1_ramp.back();
  if (phase_before_slow > 0.1f && phase_before_slow < 0.9f) {
    assert(slow_back_2_ramp.front() >= phase_before_slow - 0.02f);
  }

  // Subsequent slow pulses must track the return_ratio cleanly.
  const int verify_cycles = 4;
  std::vector<stmlib::GateFlags> slow_back_3 = MakeClockBlock(
      sample_rate, 20.0f, verify_cycles * return_ratio.q, &prev_flags);
  std::vector<float> slow_back_3_ramp(slow_back_3.size(), 0.0f);
  extractor.Process(
      return_ratio, true, &reset,
      slow_back_3.data(), slow_back_3_ramp.data(), slow_back_3.size());
  AssertAllInUnitHalfOpen(slow_back_3_ramp);

  float prev = slow_back_2_ramp.back();
  const int wraps = CountRampWraps(slow_back_3_ramp, &prev);
  assert(wraps == verify_cycles);
}

void TestRampExtractorMultipliedAndNonRampingTransitions() {
  const float sample_rate = 48000.0f;

  // Multiplied ratio {4, 1} with always_ramp_to_maximum = true.
  {
    marbles::RampExtractor extractor;
    extractor.Init(1000.0f / sample_rate, sample_rate);
    stmlib::GateFlags prev_flags = stmlib::GATE_FLAG_LOW;
    bool reset = false;
    const marbles::Ratio ratio = {4, 1};

    std::vector<stmlib::GateFlags> slow = MakeClockBlock(
        sample_rate, 20.0f, 4, &prev_flags);
    std::vector<float> ramp(slow.size(), 0.0f);
    extractor.Process(ratio, true, &reset, slow.data(), ramp.data(), slow.size());
    AssertAllInUnitHalfOpen(ramp);

    std::vector<stmlib::GateFlags> audio = MakeClockBlock(
        sample_rate, 150.0f, 12, &prev_flags);
    ramp.assign(audio.size(), 0.0f);
    extractor.Process(ratio, true, &reset, audio.data(), ramp.data(), audio.size());
    AssertAllInUnitHalfOpen(ramp);

    std::vector<stmlib::GateFlags> back = MakeClockBlock(
        sample_rate, 20.0f, 4, &prev_flags);
    ramp.assign(back.size(), 0.0f);
    extractor.Process(ratio, true, &reset, back.data(), ramp.data(), back.size());
    AssertAllInUnitHalfOpen(ramp);
  }

  // External X clock mode: ratio {1, 1}, always_ramp_to_maximum = false.
  {
    marbles::RampExtractor extractor;
    extractor.Init(8000.0f / sample_rate, sample_rate);
    stmlib::GateFlags prev_flags = stmlib::GATE_FLAG_LOW;
    bool reset = false;
    const marbles::Ratio ratio = {1, 1};

    std::vector<stmlib::GateFlags> slow = MakeClockBlock(
        sample_rate, 25.0f, 4, &prev_flags);
    std::vector<float> ramp(slow.size(), 0.0f);
    extractor.Process(ratio, false, &reset, slow.data(), ramp.data(), slow.size());
    AssertAllInUnitHalfOpen(ramp);

    std::vector<stmlib::GateFlags> audio = MakeClockBlock(
        sample_rate, 200.0f, 16, &prev_flags);
    ramp.assign(audio.size(), 0.0f);
    extractor.Process(ratio, false, &reset, audio.data(), ramp.data(), audio.size());
    AssertAllInUnitHalfOpen(ramp);

    // One slow pulse establishes the slow interval; the next rising edge exits
    // audio-rate mode cleanly to phase 0 and tracks 1:1 slow cycles.
    std::vector<stmlib::GateFlags> back_edge = MakeClockBlock(
        sample_rate, 25.0f, 1, &prev_flags);
    ramp.assign(back_edge.size(), 0.0f);
    extractor.Process(ratio, false, &reset, back_edge.data(), ramp.data(), back_edge.size());
    AssertAllInUnitHalfOpen(ramp);

    std::vector<stmlib::GateFlags> back = MakeClockBlock(
        sample_rate, 25.0f, 6, &prev_flags);
    ramp.assign(back.size(), 0.0f);
    extractor.Process(ratio, false, &reset, back.data(), ramp.data(), back.size());
    AssertAllInUnitHalfOpen(ramp);
    assert(ramp.front() < 0.05f);

    float prev = ramp.front();
    const int wraps = CountRampWraps(ramp, &prev);
    assert(wraps == 5);
  }
}

void TestRampExtractorPauseResetAfterAudioRate() {
  const float sample_rate = 32000.0f;
  marbles::RampExtractor extractor;
  extractor.Init(1000.0f / sample_rate, sample_rate);

  const marbles::Ratio ratio = {1, 2};
  stmlib::GateFlags prev_flags = stmlib::GATE_FLAG_LOW;
  bool reset = false;

  // Enter audio-rate mode.
  std::vector<stmlib::GateFlags> audio = MakeClockBlock(
      sample_rate, 160.0f, 12, &prev_flags);
  std::vector<float> audio_ramp(audio.size(), 0.0f);
  extractor.Process(ratio, true, &reset, audio.data(), audio_ramp.data(), audio.size());
  AssertAllInUnitHalfOpen(audio_ramp);

  // Pause clock low for 3.2 seconds (> 3.0 s pause threshold).
  const size_t pause_samples = static_cast<size_t>(sample_rate * 3.2f);
  std::vector<stmlib::GateFlags> pause_flags(pause_samples);
  for (size_t i = 0; i < pause_samples; ++i) {
    prev_flags = stmlib::ExtractGateFlags(prev_flags, false);
    pause_flags[i] = prev_flags;
  }
  std::vector<float> pause_ramp(pause_samples, 0.0f);
  extractor.Process(
      ratio, true, &reset, pause_flags.data(), pause_ramp.data(), pause_ramp.size());
  AssertAllInUnitHalfOpen(pause_ramp);

  // First slow pulse after the long pause should flag *reset and not free-run
  // at the old 160 Hz audio rate.
  reset = false;
  std::vector<stmlib::GateFlags> resumed = MakeClockBlock(
      sample_rate, 10.0f, 1, &prev_flags);
  std::vector<float> resumed_ramp(resumed.size(), 0.0f);
  extractor.Process(
      ratio, true, &reset, resumed.data(), resumed_ramp.data(), resumed.size());
  assert(reset);
  AssertAllInUnitHalfOpen(resumed_ramp);

  float prev = resumed_ramp.front();
  const int spurious_wraps = CountRampWraps(resumed_ramp, &prev);
  assert(spurious_wraps == 0);
}

void TestLagProcessorEndpointsInteriorAndBounds() {
  marbles::LagProcessor lag;
  lag.Init();

  // At smoothness == 1.0f, interp_amount == 1.0f and interp_linearity == 0.0f,
  // with ramp_start_ == 0.0f and value == 1.0f, Process returns the raised-
  // cosine lookup directly.
  const float first_endpoint = lag.Process(1.0f, 1.0f, 0.0f);
  assert(first_endpoint == marbles::lut_raised_cosine[0]);
  assert(first_endpoint == 0.0f);

  const float final_endpoint = lag.Process(1.0f, 1.0f, 1.0f);
  assert(final_endpoint == marbles::lut_raised_cosine[LUT_RAISED_COSINE_SIZE - 1]);
  assert(final_endpoint == 1.0f);

  // Last representable float below 1.0f must interpolate safely within the
  // final segment [255, 256] without exceeding the table end.
  const float just_below_one = std::nextafter(1.0f, 0.0f);
  const float near_end = lag.Process(1.0f, 1.0f, just_below_one);
  const float scaled = just_below_one * static_cast<float>(LUT_RAISED_COSINE_SIZE - 1);
  const int32_t idx = static_cast<int32_t>(scaled);
  assert(idx == LUT_RAISED_COSINE_SIZE - 2);
  const float frac = scaled - static_cast<float>(idx);
  const float expected_near_end =
      marbles::lut_raised_cosine[idx] +
      (marbles::lut_raised_cosine[idx + 1] - marbles::lut_raised_cosine[idx]) * frac;
  assert(std::isfinite(near_end));
  assert(Near(near_end, expected_near_end, 1e-6f));

  // Exact table knots.
  const int knots[] = {0, 1, 64, 128, 192, 255, 256};
  for (int k : knots) {
    const float phase = static_cast<float>(k) / 256.0f;
    const float out = lag.Process(1.0f, 1.0f, phase);
    assert(Near(out, marbles::lut_raised_cosine[k], 1e-6f));
  }

  // Representative interior fractional positions (unchanged linear interpolation).
  const int segments[] = {0, 1, 127, 254, 255};
  const float fractions[] = {0.25f, 0.5f, 0.75f};
  for (int k : segments) {
    for (float f : fractions) {
      const float phase = (static_cast<float>(k) + f) / 256.0f;
      const float expected =
          marbles::lut_raised_cosine[k] +
          (marbles::lut_raised_cosine[k + 1] - marbles::lut_raised_cosine[k]) * f;
      const float out = lag.Process(1.0f, 1.0f, phase);
      assert(Near(out, expected, 1e-6f));
    }
  }

  // Out-of-domain phases clamp cleanly to the first and final table entries.
  const float below = lag.Process(1.0f, 1.0f, -0.5f);
  assert(below == marbles::lut_raised_cosine[0]);
  const float above = lag.Process(1.0f, 1.0f, 1.5f);
  assert(above == marbles::lut_raised_cosine[LUT_RAISED_COSINE_SIZE - 1]);
  const float nan_out = lag.Process(
      1.0f, 1.0f, std::numeric_limits<float>::quiet_NaN());
  assert(std::isfinite(nan_out));
  assert(nan_out == marbles::lut_raised_cosine[0]);

  // Normal monotonic glide across [0.0f, 1.0f] at intermediate smoothness
  // remains smooth, bounded, and healthy after clamping.
  lag.Init();
  lag.ResetRamp();
  float previous_glide = -1.0f;
  for (int step = 0; step <= 64; ++step) {
    const float phase = static_cast<float>(step) / 64.0f;
    const float y = lag.Process(2.0f, 0.85f, phase);
    assert(std::isfinite(y));
    assert(y >= 0.0f && y <= 2.0001f);
    assert(y >= previous_glide - 1e-5f);
    previous_glide = y;
  }
  assert(previous_glide > 1.5f);
}

void TestBetaDistributionEndpointsInteriorAndBounds() {
  // Exact endpoints at u == 0.0f and u == 1.0f must select exact sub-table
  // bounds without reading past dist_icdf_*[386] (index 128 of tail).
  // Specifically, (1.0f - 0.95f) * 20.0f rounds above 1.0f in IEEE-754 float32,
  // which previously blended dist_icdf_*[387] into the output.
  const float spreads[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
  const float biases[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
  for (float s : spreads) {
    for (float b : biases) {
      const float lo = marbles::BetaDistributionSample(0.0f, s, b);
      const float hi = marbles::BetaDistributionSample(1.0f, s, b);
      assert(std::isfinite(lo) && lo == 0.0f);
      assert(std::isfinite(hi) && hi == 1.0f);
    }
  }

  // Boundary between head/body (u == 0.05f), body/tail (u == 0.95f), and
  // largest representable float below 1.0f.
  const float just_below_one = std::nextafter(1.0f, 0.0f);
  const float boundary_us[] = {0.0f, 0.05f, 0.5f, 0.95f, just_below_one, 1.0f};
  for (float s : spreads) {
    for (float b : biases) {
      for (float u : boundary_us) {
        const float y = marbles::BetaDistributionSample(u, s, b);
        assert(std::isfinite(y));
        assert(y >= 0.0f && y <= 1.0f);
      }
    }
  }

  // Exact interior table knot check (bias=0.5 -> row 4, spread=0.5 -> col 4,
  // u=0.5 -> body index 64 of dist_icdf_4_4).
  const float center = marbles::BetaDistributionSample(0.5f, 0.5f, 0.5f);
  assert(Near(center, marbles::dist_icdf_4_4[64], 1e-6f));
  assert(Near(center, 0.5f, 1e-5f));

  // Interior fractional interpolation in body, head, and tail sub-tables
  // matches exact linear interpolation between adjacent table entries.
  {
    const float u_body = (40.25f) / 128.0f;
    const float expected =
        marbles::dist_icdf_4_4[40] +
        (marbles::dist_icdf_4_4[41] - marbles::dist_icdf_4_4[40]) * 0.25f;
    assert(Near(marbles::BetaDistributionSample(u_body, 0.5f, 0.5f), expected, 1e-6f));
  }
  {
    const float u_head = (10.5f / 128.0f) * 0.05f;
    const float expected =
        marbles::dist_icdf_4_4[129 + 10] +
        (marbles::dist_icdf_4_4[129 + 11] - marbles::dist_icdf_4_4[129 + 10]) * 0.5f;
    assert(Near(marbles::BetaDistributionSample(u_head, 0.5f, 0.5f), expected, 1e-5f));
  }
  {
    const float u_tail = 0.95f + (100.5f / 128.0f) * 0.05f;
    const float scaled = (u_tail - 0.95f) * 20.0f * 128.0f;
    const int32_t idx = static_cast<int32_t>(scaled);
    const float frac = scaled - static_cast<float>(idx);
    const float expected =
        marbles::dist_icdf_4_4[258 + idx] +
        (marbles::dist_icdf_4_4[258 + idx + 1] - marbles::dist_icdf_4_4[258 + idx]) * frac;
    assert(Near(marbles::BetaDistributionSample(u_tail, 0.5f, 0.5f), expected, 1e-6f));
  }

  // Out-of-domain inputs (negative, > 1, NaN) clamp cleanly without OOB reads.
  const float nan_v = std::numeric_limits<float>::quiet_NaN();
  const float oob_vals[] = {-0.5f, 1.5f, nan_v};
  for (float v : oob_vals) {
    const float a = marbles::BetaDistributionSample(v, 0.5f, 0.5f);
    const float b = marbles::BetaDistributionSample(0.5f, v, 0.5f);
    const float c = marbles::BetaDistributionSample(0.5f, 0.5f, v);
    assert(std::isfinite(a) && a >= 0.0f && a <= 1.0f);
    assert(std::isfinite(b) && b >= 0.0f && b <= 1.0f);
    assert(std::isfinite(c) && c >= 0.0f && c <= 1.0f);
  }

  // FastBetaDistributionSample endpoints and out-of-domain bounds.
  assert(marbles::FastBetaDistributionSample(0.0f) == marbles::dist_icdf_4_3[0]);
  assert(marbles::FastBetaDistributionSample(1.0f) == marbles::dist_icdf_4_3[128]);
  assert(marbles::FastBetaDistributionSample(-0.5f) == marbles::dist_icdf_4_3[0]);
  assert(marbles::FastBetaDistributionSample(1.5f) == marbles::dist_icdf_4_3[128]);
  assert(marbles::FastBetaDistributionSample(nan_v) == marbles::dist_icdf_4_3[0]);
}

}  // namespace

int main() {
  TestRampExtractorDividedClockSemantics();
  TestRampExtractorModeTransitionsDivided(32000.0f, {1, 4}, {1, 4});
  TestRampExtractorModeTransitionsDivided(48000.0f, {1, 4}, {1, 2});
  TestRampExtractorModeTransitionsDivided(48000.0f, {1, 8}, {1, 4});
  TestRampExtractorModeTransitionsDivided(96000.0f, {1, 4}, {1, 4});
  TestRampExtractorMultipliedAndNonRampingTransitions();
  TestRampExtractorPauseResetAfterAudioRate();
  TestLagProcessorEndpointsInteriorAndBounds();
  TestBetaDistributionEndpointsInteriorAndBounds();
  return 0;
}
