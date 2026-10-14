// Testy logiki ładowania na komputerze: pio test -e native
#include <unity.h>

#include "cell_sim.h"
#include "charge_manager.h"
#include "sim_scenario.h"

using namespace charge;

#define ASSERT_STATE(expected, actual) TEST_ASSERT_EQUAL_STRING(to_string(expected), to_string(actual))

namespace {

// Ładowarka z symulowanymi ogniwami; domyślnie wszystkie gniazda puste.
struct Bench {
  ChargeManager manager;
  CellSim cell[kSlotCount];
  uint32_t now_ms = 0;

  ChargerSummary tick(bool powered = true) {
    MeasurementFrame f;
    now_ms += 1000;
    f.timestamp_ms = now_ms;
    f.chargers_powered = powered;
    for (int i = 0; i < kSlotCount; ++i) {
      cell[i].step(1.0f, powered, f.slot[i].voltage_v, f.slot[i].current_a);
      f.slot[i].valid = true;
    }
    manager.update(f);
    return manager.summary();
  }

  // Krótkie wyłączenie zasilania, żeby rozpoznać puste gniazda.
  ChargerSummary probe() {
    tick(false);
    return tick(false);
  }
};

ChargerSummary run_until(Bench& b, int slot, SlotState target, int max_s) {
  ChargerSummary s = b.tick();
  for (int t = 0; t < max_s && s.slot[slot].state != target; ++t) s = b.tick();
  return s;
}

// Ramka z zadanym V i I w gnieździe 0; pozostałe gniazda puste.
MeasurementFrame frame(uint32_t t_s, float v, float i, bool powered = true) {
  MeasurementFrame f;
  f.timestamp_ms = t_s * 1000;
  f.chargers_powered = powered;
  for (int k = 0; k < kSlotCount; ++k) {
    f.slot[k].voltage_v = powered ? 4.2f : 0.0f;
    f.slot[k].current_a = 0.0f;
    f.slot[k].valid = true;
  }
  f.slot[0].voltage_v = v;
  f.slot[0].current_a = i;
  return f;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_full_charge_cycle() {
  Bench b;
  CellSim& c = b.cell[0];
  c.present = true;
  c.soc = 0.05f;
  const float soc0 = c.soc;
  b.probe();

  bool seen_cc = false, seen_cv = false;
  int32_t ttf_at_1h = -1;
  uint32_t t = 0;
  ChargerSummary s;
  for (t = 1; t <= 6 * 3600; ++t) {
    s = b.tick();
    const SlotState st = s.slot[0].state;
    if (st == SlotState::CC) {
      seen_cc = true;
      TEST_ASSERT_FALSE(seen_cv);
    }
    if (st == SlotState::CV) seen_cv = true;
    if (t == 3600) ttf_at_1h = s.slot[0].time_to_full_s;
    if (st == SlotState::Full) break;
  }

  ASSERT_STATE(SlotState::Full, s.slot[0].state);
  TEST_ASSERT_TRUE(seen_cc);
  TEST_ASSERT_TRUE(seen_cv);

  const float real_mah = (c.soc - soc0) * c.capacity_mah;
  TEST_ASSERT_FLOAT_WITHIN(0.02f * real_mah, real_mah, s.slot[0].charged_mah);
  TEST_ASSERT_FLOAT_WITHIN(0.10f * c.capacity_mah, c.capacity_mah, s.slot[0].capacity_mah);
  TEST_ASSERT_TRUE(s.slot[0].capacity_reliable);
  TEST_ASSERT_EQUAL(1, s.slot[0].completed_charges);
  TEST_ASSERT_EQUAL(1, s.cells_present);
  TEST_ASSERT_EQUAL(0, s.cells_charging);

  // Prognoza po godzinie a rzeczywisty czas do końca.
  const float real_left = t - 3600.0f;
  TEST_ASSERT_FLOAT_WITHIN(0.20f * real_left, real_left, static_cast<float>(ttf_at_1h));
}

void test_precharge_then_cc() {
  Bench b;
  b.cell[0].present = true;
  b.cell[0].soc = 0.008f;  // ok. 2,84 V
  b.probe();

  ChargerSummary s = b.tick();
  ASSERT_STATE(SlotState::Precharge, s.slot[0].state);
  TEST_ASSERT_EQUAL(-1, s.slot[0].time_to_full_s);

  s = run_until(b, 0, SlotState::CC, 20 * 60);
  ASSERT_STATE(SlotState::CC, s.slot[0].state);
}

void test_precharge_timeout() {
  ChargeManager m;
  ChargerSummary s;
  uint32_t t = 0;
  for (; t <= 31 * 60; ++t) {
    m.update(frame(t, 2.5f, 0.1f));  // uszkodzone ogniwo: napięcie nie rośnie
    s = m.summary();
    if (s.slot[0].state == SlotState::Error) break;
  }
  ASSERT_STATE(SlotState::Error, s.slot[0].state);
  TEST_ASSERT_EQUAL_STRING("precharge_timeout", to_string(s.slot[0].error));
  TEST_ASSERT_TRUE(t >= 30 * 60 && t <= 30 * 60 + 2);
  TEST_ASSERT_TRUE(s.alarm);
  TEST_ASSERT_TRUE(s.request_power_cut);
}

void test_overvoltage_and_reset() {
  ChargeManager m;
  m.update(frame(0, 4.20f, 0.5f));
  m.update(frame(1, 4.30f, 0.5f));
  m.update(frame(2, 4.30f, 0.5f));
  ASSERT_STATE(SlotState::CV, m.summary().slot[0].state);  // jeszcze w czasie tolerancji

  m.update(frame(3, 4.30f, 0.5f));
  ChargerSummary s = m.summary();
  ASSERT_STATE(SlotState::Error, s.slot[0].state);
  TEST_ASSERT_EQUAL_STRING("over_voltage", to_string(s.slot[0].error));
  TEST_ASSERT_TRUE(s.request_power_cut);

  m.reset_error(0);
  s = m.summary();
  ASSERT_STATE(SlotState::Unknown, s.slot[0].state);
  TEST_ASSERT_FALSE(s.alarm);
}

void test_removal_during_cc_then_probe() {
  Bench b;
  b.cell[0].present = true;
  b.cell[0].soc = 0.3f;
  b.probe();
  ChargerSummary s = run_until(b, 0, SlotState::CC, 60);
  for (int t = 0; t < 60; ++t) s = b.tick();
  TEST_ASSERT_TRUE(s.slot[0].charged_mah > 10.0f);

  b.cell[0].present = false;
  for (int t = 0; t < 5; ++t) s = b.tick();
  ASSERT_STATE(SlotState::Unknown, s.slot[0].state);
  TEST_ASSERT_TRUE(s.request_presence_probe);

  s = b.probe();
  ASSERT_STATE(SlotState::Empty, s.slot[0].state);
  TEST_ASSERT_EQUAL(0, s.cells_present);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, s.slot[0].charged_mah);
}

void test_boot_full_cell_needs_probe() {
  ChargeManager m;
  for (uint32_t t = 0; t < 5; ++t) m.update(frame(t, 4.18f, 0.0f));
  ChargerSummary s = m.summary();
  ASSERT_STATE(SlotState::Unknown, s.slot[0].state);  // pełne ogniwo czy puste gniazdo?
  TEST_ASSERT_TRUE(s.request_presence_probe);

  m.update(frame(5, 4.17f, 0.0f, false));
  m.update(frame(6, 4.17f, 0.0f, false));
  s = m.summary();
  ASSERT_STATE(SlotState::Idle, s.slot[0].state);
  ASSERT_STATE(SlotState::Empty, s.slot[1].state);
  TEST_ASSERT_FLOAT_WITHIN(3.0f, 98.0f, s.slot[0].soc_percent);

  for (uint32_t t = 7; t < 20; ++t) m.update(frame(t, 4.18f, 0.0f));
  s = m.summary();
  ASSERT_STATE(SlotState::Full, s.slot[0].state);
  TEST_ASSERT_EQUAL(1, s.cells_present);
  TEST_ASSERT_EQUAL(0, s.slot[0].completed_charges);  // nie było sesji ładowania
}

void test_topup_after_probe_stays_full() {
  Bench b;
  b.cell[0].present = true;
  b.cell[0].soc = 0.90f;
  b.probe();
  ChargerSummary s = run_until(b, 0, SlotState::Full, 3 * 3600);
  ASSERT_STATE(SlotState::Full, s.slot[0].state);

  b.probe();  // po włączeniu zasilania TP4056 chwilę dopełnia ogniwo
  for (int t = 0; t < 120; ++t) {
    s = b.tick();
    ASSERT_STATE(SlotState::Full, s.slot[0].state);
  }
  TEST_ASSERT_EQUAL(1, s.slot[0].completed_charges);
}

void test_new_cell_after_full_starts_new_session() {
  Bench b;
  CellSim& c = b.cell[0];
  c.present = true;
  c.soc = 0.90f;
  b.probe();
  ChargerSummary s = run_until(b, 0, SlotState::Full, 3 * 3600);
  ASSERT_STATE(SlotState::Full, s.slot[0].state);
  TEST_ASSERT_TRUE(s.slot[0].charged_mah > 100.0f);

  // Ogniwo podmienione bez wyłączania zasilania.
  c.soc = 0.3f;
  c.terminated = false;
  s = b.tick();
  ASSERT_STATE(SlotState::CC, s.slot[0].state);
  TEST_ASSERT_TRUE(s.slot[0].charged_mah < 1.0f);
  TEST_ASSERT_EQUAL(1, s.slot[0].completed_charges);
}

void test_summary_and_probe_request() {
  Bench b;
  b.cell[0].present = true;
  b.cell[0].soc = 0.3f;
  b.cell[1].present = true;
  b.cell[1].soc = 0.998f;

  ChargerSummary s = b.tick();
  TEST_ASSERT_TRUE(s.request_presence_probe);  // puste gniazda są na razie Unknown

  b.probe();
  for (int t = 0; t < 120; ++t) s = b.tick();
  ASSERT_STATE(SlotState::CC, s.slot[0].state);
  ASSERT_STATE(SlotState::Full, s.slot[1].state);
  ASSERT_STATE(SlotState::Empty, s.slot[2].state);
  TEST_ASSERT_EQUAL(2, s.cells_present);
  TEST_ASSERT_EQUAL(1, s.cells_charging);
  TEST_ASSERT_FALSE(s.request_presence_probe);

  for (int t = 0; t < 300; ++t) s = b.tick();
  TEST_ASSERT_TRUE(s.request_presence_probe);  // minął probe_interval_s
}

void test_invalid_samples_ignored() {
  ChargeManager m;
  m.update(frame(0, 3.7f, 1.0f));
  ASSERT_STATE(SlotState::CC, m.summary().slot[0].state);

  for (uint32_t t = 1; t < 10; ++t) {
    MeasurementFrame f = frame(t, 0.0f, 0.0f);
    f.slot[0].valid = false;
    m.update(f);
  }
  ASSERT_STATE(SlotState::CC, m.summary().slot[0].state);
}

void test_counters_restore() {
  ChargeManager m;
  SlotCounters c;
  c.completed_charges = 7;
  c.total_charged_mah = 15000.0f;
  c.equivalent_cycles = 6.0f;
  m.set_counters(3, c);
  TEST_ASSERT_EQUAL(7, m.summary().slot[3].completed_charges);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, m.summary().slot[3].equivalent_cycles);
}

// Scenariusz trybu symulacji tak, jak działa w firmware: ramki co 10 s czasu symulacji,
// próba obecności po starcie i na żądanie logiki (2 ramki bez zasilania).
void test_demo_scenario() {
  const uint32_t kSpeedup = 10;
  ChargeConfig cfg;
  cfg.max_sample_gap_s *= kSpeedup;
  cfg.probe_interval_s *= kSpeedup;
  ChargeManager m(cfg);
  SimScenario sim;
  int probe_frames_left = 2;
  ChargerSummary s;

  const SlotState at_15_min[kSlotCount] = {SlotState::CC, SlotState::Full, SlotState::CC, SlotState::CC,
                                           SlotState::Empty, SlotState::Full, SlotState::CC, SlotState::Empty};
  while (sim.time_s() < 32 * 60) {
    MeasurementFrame f;
    sim.advance(kSpeedup, probe_frames_left == 0, f);
    m.update(f);
    s = m.summary();
    if (probe_frames_left > 0) --probe_frames_left;
    else if (s.request_presence_probe) probe_frames_left = 2;

    if (sim.time_s() == 15 * 60) {
      for (int i = 0; i < kSlotCount; ++i) ASSERT_STATE(at_15_min[i], s.slot[i].state);
      TEST_ASSERT_EQUAL(6, s.cells_present);
    }
    if (sim.time_s() == 22 * 60) ASSERT_STATE(SlotState::Empty, s.slot[2].state);  // wyjęte po 20 min
  }
  ASSERT_STATE(SlotState::CC, s.slot[4].state);  // włożone po 30 min
  TEST_ASSERT_EQUAL(6, s.cells_present);
  TEST_ASSERT_FALSE(s.alarm);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_full_charge_cycle);
  RUN_TEST(test_precharge_then_cc);
  RUN_TEST(test_precharge_timeout);
  RUN_TEST(test_overvoltage_and_reset);
  RUN_TEST(test_removal_during_cc_then_probe);
  RUN_TEST(test_boot_full_cell_needs_probe);
  RUN_TEST(test_topup_after_probe_stays_full);
  RUN_TEST(test_new_cell_after_full_starts_new_session);
  RUN_TEST(test_summary_and_probe_request);
  RUN_TEST(test_invalid_samples_ignored);
  RUN_TEST(test_counters_restore);
  RUN_TEST(test_demo_scenario);
  return UNITY_END();
}
