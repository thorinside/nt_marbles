// Included by the real plugin integration harness inside its anonymous namespace.
// Keep this explicit inventory independent of the plugin's descriptor table.
struct ExpectedParameter {
  const char* name;
  int minimum;
  int maximum;
  int initial;
};

const ExpectedParameter kExpectedParameters[] = {
    {"T Rate", -60, 60, 0},
    {"T Bias", 0, 100, 50}, {"T Jitter", 0, 100, 0},
    {"T Range", 0, 2, 1}, {"T Gate Length", 0, 100, 50},
    {"T Gate Randomness", 0, 100, 0}, {"T Model", 0, 5, 0},
    {"T Deja Vu", 0, 2, 0}, {"X Spread", 0, 100, 50},
    {"X Bias", 0, 100, 50}, {"X Steps", 0, 100, 75},
    {"Y Spread", 0, 100, 50}, {"Y Bias", 0, 100, 50},
    {"Y Steps", 0, 100, 0}, {"X Relationship", 0, 2, 0},
    {"X Deja Vu", 0, 2, 0}, {"Deja Vu Amount", 0, 100, 0},
    {"Deja Vu Length", 0, 11, 0}, {"X Range", 0, 2, 2},
    {"X Register", 0, 1, 0}, {"X Scale", 0, 5, 0},
    {"Y Range", 0, 2, 2}, {"Y Divider", 0, 11, 6},
    {"T Clock", 0, 64, 1}, {"X Clock", 0, 64, 1}, {"Reset", 0, 64, 2},
    {"T1 Output", 0, 64, 15}, {"X1 Output", 0, 64, 16},
    {"T2 Output", 0, 64, 17}, {"X2 Output", 0, 64, 18},
    {"T3 Output", 0, 64, 19}, {"X3 Output", 0, 64, 20},
    {"Y Output", 0, 64, 0}, {"X Register CV", 0, 64, 0},
    {"T1 Output mode", 0, 1, 0}, {"X1 Output mode", 0, 1, 0},
    {"T2 Output mode", 0, 1, 0}, {"X2 Output mode", 0, 1, 0},
    {"T3 Output mode", 0, 1, 0}, {"X3 Output mode", 0, 1, 0},
    {"Y Output mode", 0, 1, 0},
};

void TestParameterInventory(bool print) {
  Fixture fixture;
  const size_t count = sizeof(kExpectedParameters) / sizeof(kExpectedParameters[0]);
  assert(count == 41 && fixture.requirements.numParameters == count);
  assert(kNT_lastBus == 64);
  if (print) std::puts("| Parameter | Min | Max | Default | Mapping |\n| --- | ---: | ---: | ---: | --- |");
  for (size_t i = 0; i < count; ++i) {
    const ExpectedParameter& expected = kExpectedParameters[i];
    const _NT_parameter& actual = fixture.algorithm->parameters[i];
    assert(std::strcmp(expected.name, actual.name) == 0);
    assert(actual.min == expected.minimum && actual.max == expected.maximum);
    assert(actual.def == expected.initial);
    assert(actual.min <= actual.def && actual.def <= actual.max);
    if (!print) continue;
    std::printf("| %s | %d | %d | %d | ", actual.name, actual.min, actual.max, actual.def);
    if (actual.enumStrings) {
      for (int v = actual.min; v <= actual.max; ++v) {
        assert(actual.enumStrings[v - actual.min]);
        std::printf("%s%d=%s", v == actual.min ? "" : "; ", v, actual.enumStrings[v - actual.min]);
      }
    } else if (actual.unit == kNT_unitPercent) {
      std::printf("value / 100, clamped to [0,1]");
    } else if (actual.unit == kNT_unitOutputMode) {
      std::printf("0=Add; 1=Replace");
    } else if (actual.unit == kNT_unitCvInput || actual.unit == kNT_unitCvOutput) {
      std::printf("0=disconnected; 1..64=host bus (invalid routes disconnected)");
    } else {
      assert(i == 0);
      std::printf("(value+60)/120 knob position; 0..100%% display; exponential rate / external ratio");
    }
    std::puts(" |");
  }
}

void BoundaryProfile(Fixture& fixture, bool external) {
  fixture.values[fixture.parameter("T Clock")] = external ? 1 : 0;
  fixture.values[fixture.parameter("X Clock")] = external ? 1 : 0;
  fixture.values[fixture.parameter("T Rate")] = 60;
  fixture.values[fixture.parameter("Y Divider")] = 11;
  fixture.values[fixture.parameter("Y Steps")] = 100;
  fixture.values[fixture.parameter("Y Output")] = 21;
  fixture.values[fixture.parameter("X Register CV")] = 3;
}

void RunBoundarySignal(Fixture& fixture, int samples = 2048) {
  // Exact-sized host allocations expose final-bus and final-frame accesses to
  // ASan. Alternate minimum and maximum legal step sizes within one instance.
  std::vector<float> large(kNT_lastBus * kTestFrames);
  std::vector<float> small(kNT_lastBus * 4);
  int sample = 0;
  for (int block = 0; sample < samples; ++block) {
    const int frames = block % 2 ? 4 : kTestFrames;
    std::vector<float>& buses = block % 2 ? small : large;
    for (int bus = 0; bus < kNT_lastBus; ++bus) {
      for (int i = 0; i < frames; ++i) {
        const int s = sample + i;
        buses[bus * frames + i] = bus == 1 ? (s == 0 ? 5.0f : 0.0f) :
            (bus == 2 ? (s % 64 < 32 ? -5.0f : 5.0f) :
                        (s % 16 < 8 ? 5.0f : 0.0f));
      }
    }
    fixture.factory->step(fixture.algorithm, buses.data(), frames / 4);
    for (float v : buses) assert(std::isfinite(v));
    sample += frames;
  }
  for (int workspace : {-1, 1}) {
    _NT_uiData ui = {};
    ui.encoders[0] = workspace;
    fixture.factory->customUi(fixture.algorithm, ui);
    _NT_float3 pots = {};
    fixture.factory->setupUi(fixture.algorithm, pots);
    for (int i = 0; i < 3; ++i) assert(std::isfinite(pots[i]));
    ClearDrawCalls();
    assert(fixture.factory->draw(fixture.algorithm));
  }
  char display[kNT_parameterStringSize] = {};
  fixture.factory->parameterString(fixture.algorithm, 0, fixture.values[0], display);
}

void TestRegisterEndpointTransitions() {
  for (float volts : {-5.0f, 5.0f}) {
    for (int relationship = 0; relationship <= 2; ++relationship) {
      Fixture fixture;
      BoundaryProfile(fixture, true);
      fixture.values[fixture.parameter("X Relationship")] = relationship;
      std::vector<float> buses(kNT_lastBus * kTestFrames);
      for (int phase = 0; phase < 2; ++phase) {
        fixture.values[fixture.parameter("X Register")] = phase == 0;
        // Capture the endpoint, then super-lock and replay it through the
        // pseudo-random hash when leaving register mode (2^32 seed before fix).
        fixture.values[fixture.parameter("X Deja Vu")] = phase == 0 ? 0 : 2;
        for (int sample = 0; sample < 4096; sample += kTestFrames) {
          std::fill(buses.begin(), buses.end(), 0.0f);
          for (int i = 0; i < kTestFrames; ++i) {
            buses[i] = (sample + i) % 128 < 64 ? 5.0f : 0.0f;
            buses[2 * kTestFrames + i] = volts;
          }
          fixture.factory->step(fixture.algorithm, buses.data(), kTestFrames / 4);
          for (float v : buses) assert(std::isfinite(v));
        }
      }
    }
  }
}

void TestRepeatedLifecycle() {
  // The NT API has no destructor callback: the host owns all four arenas and
  // parameter storage. Exercise both fresh host allocation/free and in-place
  // preset reconstruction with exactly the reported requirement sizes.
  for (int cycle = 0; cycle < 1000; ++cycle) {
    Fixture fixture;
    BoundaryProfile(fixture, true);
    for (size_t p = 0; p < 23; ++p) {
      fixture.values[p] = cycle % 2 ? kExpectedParameters[p].maximum :
                                     kExpectedParameters[p].minimum;
    }
    RunBoundarySignal(fixture, 256);
    // Poison arenas with alternating 0xAA / 0xFF (non-bool / NaN float bytes)
    // before in-place preset reconstruction to catch uninitialized fields.
    const uint8_t poison = (cycle % 2) ? 0xFF : 0xAA;
    std::fill(fixture.sram.begin(), fixture.sram.end(), poison);
    std::fill(fixture.dram.begin(), fixture.dram.end(), poison);
    std::fill(fixture.dtc.begin(), fixture.dtc.end(), poison);
    std::fill(fixture.itc.begin(), fixture.itc.end(), poison);
    _NT_algorithmMemoryPtrs pointers = {
        fixture.sram.data(), fixture.dram.data(), fixture.dtc.data(), fixture.itc.data()};
    fixture.algorithm = fixture.factory->construct(pointers, fixture.requirements, nullptr);
    fixture.algorithm->v = fixture.values.data();
    fixture.algorithm->vIncludingCommon = fixture.values.data();
    gAlgorithm = fixture.algorithm;
    RunBoundarySignal(fixture, 256);
  }
  TestRegisterEndpointTransitions();
  ClearDrawCalls();
  gDrawnText.shrink_to_fit();
  gDrawnShapes.shrink_to_fit();
  std::puts("lifecycle coverage: 1000 host allocation/free cycles, 2000 constructions; register endpoint transitions passed");
}

void TestEveryParameterValueAndBoundary() {
  TestParameterInventory(false);
  size_t cases = 0;
  for (bool external : {false, true}) {
    for (size_t p = 0; p < 41; ++p) {
      const ExpectedParameter& expected = kExpectedParameters[p];
      Fixture fixture;
      BoundaryProfile(fixture, external);
      // Every legal integer, not merely endpoints: includes all enum entries,
      // all 64 routes plus disconnected, and every percentage/rate coordinate.
      for (int value = expected.minimum; value <= expected.maximum; ++value) {
        fixture.values[p] = value;
        RunBoundarySignal(fixture);
        ++cases;
      }
      for (int value : {expected.initial, expected.minimum - 1,
                        expected.maximum + 1, -32768, 32767}) {
        fixture.values[p] = value;
        RunBoundarySignal(fixture);
        ++cases;
      }
      // Cold-start both endpoints as well as exercising live transitions.
      for (int value : {expected.minimum, expected.maximum}) {
        Fixture cold;
        BoundaryProfile(cold, external);
        cold.values[p] = value;
        RunBoundarySignal(cold);
        ++cases;
      }
    }
  }
  // Every pair of musical controls at all four min/max combinations. The
  // external profile drives X and Y even when the internal rate is very slow.
  size_t pairs = 0;
  for (size_t a = 0; a < 23; ++a) {
    for (size_t b = a + 1; b < 23; ++b) {
      for (int av : {kExpectedParameters[a].minimum, kExpectedParameters[a].maximum}) {
        for (int bv : {kExpectedParameters[b].minimum, kExpectedParameters[b].maximum}) {
          Fixture fixture;
          BoundaryProfile(fixture, true);
          fixture.values[a] = av;
          fixture.values[b] = bv;
          RunBoundarySignal(fixture);
          ++pairs;
        }
      }
    }
  }
  // All-at-once endpoint presets, including deliberate output aliasing at bus
  // 64. Keep input clocks/reset separately routed so DSP continues to advance.
  for (bool maximum : {false, true}) {
    Fixture fixture;
    for (size_t p = 0; p < 41; ++p) {
      fixture.values[p] = maximum ? kExpectedParameters[p].maximum : kExpectedParameters[p].minimum;
    }
    RunBoundarySignal(fixture);
    fixture.values[fixture.parameter("T Clock")] = 1;
    fixture.values[fixture.parameter("X Clock")] = 1;
    fixture.values[fixture.parameter("Reset")] = 2;
    RunBoundarySignal(fixture, 16384);
  }
  // Fastest and slowest internal combinations must actually cross a clock,
  // not merely set their parameters during a short run.
  for (bool maximum : {false, true}) {
    Fixture fixture;
    BoundaryProfile(fixture, false);
    fixture.values[fixture.parameter("T Rate")] = maximum ? 60 : -60;
    fixture.values[fixture.parameter("T Range")] = maximum ? 2 : 0;
    RunBoundarySignal(fixture, (maximum ? 1 : 65) * NT_TEST_SAMPLE_RATE);
  }
  // Invalid host sizes must return without dereferencing the null bus pointer
  // or overflowing numFramesBy4 * 4. Normal host sizes remain covered above.
  Fixture fixture;
  for (int size : {0, -1, kTestFrames / 4 + 1, INT_MAX, INT_MIN}) {
    fixture.factory->step(fixture.algorithm, nullptr, size);
  }
  // Out-of-range parameters combined with customUi button/encoder/pot events
  // (including NaN/Inf pots) and non-finite input buses must stay in bounds.
  const float nan_v = std::numeric_limits<float>::quiet_NaN();
  const float inf_v = std::numeric_limits<float>::infinity();
  {
    Fixture ui_fixture;
    BoundaryProfile(ui_fixture, true);
    for (int corrupt : {-32768, -2, 32767}) {
      for (int workspace : {-1, 1}) {
        const int deja = ui_fixture.parameter(workspace > 0 ? "X Deja Vu" : "T Deja Vu");
        const int mode = ui_fixture.parameter(workspace > 0 ? "X Relationship" : "T Model");
        ui_fixture.values[deja] = static_cast<int16_t>(corrupt);
        ui_fixture.values[mode] = static_cast<int16_t>(corrupt);
        _NT_uiData ui = {};
        ui.encoders[0] = workspace;
        ui.encoders[1] = 1;
        ui.controls = kNT_encoderButtonR | kNT_potL | kNT_potC | kNT_potR;
        ui.pots[0] = nan_v;
        ui.pots[1] = -inf_v;
        ui.pots[2] = inf_v;
        ui_fixture.factory->customUi(ui_fixture.algorithm, ui);
        assert(ui_fixture.values[deja] >= 0 && ui_fixture.values[deja] <= 2);
        assert(ui_fixture.values[mode] >= 0 &&
               ui_fixture.values[mode] <= (workspace > 0 ? 2 : 5));
        ClearDrawCalls();
        assert(ui_fixture.factory->draw(ui_fixture.algorithm));
      }
    }
    std::vector<float> buses(kNT_lastBus * kTestFrames, 0.0f);
    for (float bad : {nan_v, -inf_v, inf_v}) {
      std::fill(buses.begin(), buses.end(), 0.0f);
      for (int i = 0; i < kTestFrames; ++i) {
        buses[0 * kTestFrames + i] = bad;  // T Clock / X Clock
        buses[1 * kTestFrames + i] = bad;  // Reset
        buses[2 * kTestFrames + i] = bad;  // X Register CV
      }
      ui_fixture.values[ui_fixture.parameter("X Register")] = 1;
      ui_fixture.factory->step(ui_fixture.algorithm, buses.data(), kTestFrames / 4);
      for (int out_bus : {14, 15, 16, 17, 18, 19, 20}) {
        for (int i = 0; i < kTestFrames; ++i) {
          assert(std::isfinite(buses[out_bus * kTestFrames + i]));
        }
      }
    }
  }
  std::printf("parameter boundary coverage: 41 descriptors, %zu value/context cases, %zu pairwise endpoint cases; %d Hz / %d frames\n",
              cases, pairs, NT_TEST_SAMPLE_RATE, kTestFrames);
}
