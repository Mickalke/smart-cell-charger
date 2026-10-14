#include "slot_tracker.h"

#include <algorithm>
#include <cmath>

#include "soc_estimator.h"

namespace charge {

namespace {
// W CV prąd uznajemy za opadający, gdy spadnie poniżej 95 % szczytu.
constexpr float kDecayBand = 0.95f;
}  // namespace

SlotTracker::SlotTracker(const ChargeConfig& cfg) : cfg_(cfg) {}

void SlotTracker::update(const SlotSample& sample, uint32_t now_ms, bool powered) {
  if (!sample.valid) return;  // próbka odrzucona: zostajemy przy ostatnim stanie

  float dt_s = 0;
  if (has_sample_) {
    dt_s = static_cast<uint32_t>(now_ms - last_sample_ms_) / 1000.0f;
    if (dt_s > cfg_.max_sample_gap_s) dt_s = 0;
  }
  has_sample_ = true;
  last_sample_ms_ = now_ms;
  voltage_v_ = sample.voltage_v;
  current_a_ = sample.current_a;
  powered_ = powered;

  if (powered) update_powered(dt_s);
  else update_unpowered();
}

// Zasilanie ładowarek wyłączone: prądu nie ma, napięcie to napięcie spoczynkowe
// ogniwa albo ~0 V w pustym gnieździe. Tylko tak da się pewnie odróżnić puste
// gniazdo od naładowanego ogniwa (przy zasilaniu oba dają ~4,2 V i 0 A).
void SlotTracker::update_unpowered() {
  in_drop_ = false;
  zero_current_s_ = 0;
  over_voltage_s_ = 0;
  over_current_s_ = 0;

  if (voltage_v_ < cfg_.probe_present_voltage_v) {
    session_ = Session();
    error_ = ErrorCode::None;  // wyjęcie ogniwa kasuje błąd
    state_ = SlotState::Empty;
    return;
  }
  idle_soc_ = soc_from_ocv(voltage_v_);
  if (state_ == SlotState::Unknown || state_ == SlotState::Empty) state_ = SlotState::Idle;
  // Precharge/CC/CV: ładowanie wstrzymane, stan zostaje do powrotu zasilania.
}

void SlotTracker::update_powered(float dt_s) {
  const bool flowing = current_a_ >= cfg_.presence_current_a;
  track_current_drop(flowing, dt_s);

  check_errors(dt_s);
  if (state_ == SlotState::Error) return;  // trzyma do reset_error() albo wyjęcia ogniwa

  switch (state_) {
    case SlotState::Unknown:
    case SlotState::Empty:
      if (flowing) begin_charging();
      break;
    case SlotState::Idle:
      if (flowing) begin_charging();
      else if (zero_current_s_ >= cfg_.idle_to_full_s) mark_full();
      break;
    case SlotState::Precharge:
    case SlotState::CC:
    case SlotState::CV:
      if (flowing) {
        update_phase();
      } else if (zero_current_s_ >= cfg_.zero_current_confirm_s) {
        // TP4056 kończy ładowanie w CV, gdy prąd spadnie do I_set / 10.
        // Nagły zanik większego prądu oznacza raczej wyjęcie ogniwa.
        const bool terminated = state_ == SlotState::CV &&
                                current_before_drop_ <= 2.0f * cfg_.termination_current_a;
        if (terminated) mark_full();
        else state_ = SlotState::Unknown;
      }
      break;
    case SlotState::Full:
      // Po włączeniu zasilania TP4056 chwilę dopełnia ogniwo, to nadal Full.
      // Prąd przy niskim napięciu oznacza nowe ogniwo włożone w miejsce starego.
      if (flowing && estimate_ocv(voltage_v_, current_a_, cfg_) < cfg_.new_cell_ocv_v) begin_charging();
      break;
    case SlotState::Error:
      break;
  }

  if (session_.active && flowing) accumulate_charge(dt_s);
  if (charging()) {
    session_.charge_time_s += dt_s;
    if (state_ == SlotState::Precharge) session_.precharge_time_s += dt_s;
  }
  update_estimates(dt_s);
}

void SlotTracker::track_current_drop(bool flowing, float dt_s) {
  if (flowing) {
    in_drop_ = false;
    zero_current_s_ = 0;
  } else if (!in_drop_) {
    // Filtr FIR rozmywa skok prądu, więc bierzemy maksimum z kilku ostatnich próbek.
    in_drop_ = true;
    zero_current_s_ = 0;
    current_before_drop_ = *std::max_element(recent_current_, recent_current_ + kRecent);
  } else {
    zero_current_s_ += dt_s;
  }
  recent_current_[recent_pos_] = current_a_;
  recent_pos_ = (recent_pos_ + 1) % kRecent;
}

void SlotTracker::check_errors(float dt_s) {
  if (state_ == SlotState::Error) return;

  over_voltage_s_ = (cell_present() && voltage_v_ > cfg_.overvoltage_v) ? over_voltage_s_ + dt_s : 0;
  over_current_s_ = current_a_ > cfg_.overcurrent_a ? over_current_s_ + dt_s : 0;

  if (over_voltage_s_ >= cfg_.overvoltage_hold_s) {
    raise_error(ErrorCode::OverVoltage);
  } else if (over_current_s_ >= cfg_.overcurrent_hold_s) {
    raise_error(ErrorCode::OverCurrent);
  } else if (charging() && session_.charge_time_s >= cfg_.max_charge_time_s) {
    raise_error(ErrorCode::ChargeTimeout);
  } else if (state_ == SlotState::Precharge &&
             session_.precharge_time_s >= cfg_.max_precharge_time_s) {
    raise_error(ErrorCode::PrechargeTimeout);
  }
}

void SlotTracker::raise_error(ErrorCode e) {
  error_ = e;
  state_ = SlotState::Error;
  session_.time_to_full_s = -1;
}

void SlotTracker::reset_error() {
  if (state_ != SlotState::Error) return;
  error_ = ErrorCode::None;
  session_ = Session();  // liczniki czasu od nowa, inaczej limit zadziała od razu
  state_ = SlotState::Unknown;
  over_voltage_s_ = 0;
  over_current_s_ = 0;
}

void SlotTracker::update_phase() {
  const float v = voltage_v_;
  const float h = cfg_.state_hysteresis_v;
  switch (state_) {
    case SlotState::Precharge:
      if (v >= cfg_.precharge_voltage_v + h) state_ = SlotState::CC;
      break;
    case SlotState::CC:
      if (v >= cfg_.cv_entry_voltage_v) state_ = SlotState::CV;
      else if (v < cfg_.precharge_voltage_v - h) state_ = SlotState::Precharge;
      break;
    case SlotState::CV:
      if (v < cfg_.cv_entry_voltage_v - h) state_ = SlotState::CC;
      break;
    default:
      break;
  }
}

void SlotTracker::begin_charging() {
  const float ocv = estimate_ocv(voltage_v_, current_a_, cfg_);
  const bool same_cell = session_.active && !session_.completed &&
                         std::fabs(ocv - session_.last_ocv_v) <= cfg_.resume_max_ocv_diff_v;
  if (!same_cell) start_session(ocv);

  if (voltage_v_ < cfg_.precharge_voltage_v) state_ = SlotState::Precharge;
  else if (voltage_v_ >= cfg_.cv_entry_voltage_v) state_ = SlotState::CV;
  else state_ = SlotState::CC;
}

void SlotTracker::start_session(float ocv_v) {
  session_ = Session();
  session_.active = true;
  session_.soc_start = soc_from_ocv(ocv_v);
  session_.soc = session_.soc_start;
  session_.last_ocv_v = ocv_v;
}

void SlotTracker::mark_full() {
  state_ = SlotState::Full;
  if (!session_.active || session_.completed) return;

  session_.completed = true;
  session_.soc = 100.0f;
  session_.time_to_full_s = 0;
  counters_.completed_charges++;

  const float cap = capacity_from_charge(session_.charged_mah, session_.soc_start, 100.0f);
  if (cap > 0) {
    session_.capacity_mah = cap;
    session_.capacity_reliable = session_.soc_start <= cfg_.reliable_start_soc_percent;
  }
}

void SlotTracker::accumulate_charge(float dt_s) {
  const float mah = current_a_ * dt_s / 3.6f;  // 1 A·s = 1/3,6 mAh
  session_.charged_mah += mah;
  counters_.total_charged_mah += mah;
  const float cap = session_.capacity_reliable ? session_.capacity_mah : cfg_.nominal_capacity_mah;
  counters_.equivalent_cycles += mah / cap;
}

void SlotTracker::update_estimates(float dt_s) {
  if (!session_.active) return;
  if (!charging()) {
    if (state_ != SlotState::Full) session_.time_to_full_s = -1;
    return;
  }
  if (current_a_ < cfg_.presence_current_a) return;  // prąd zanika, czekamy na decyzję

  const float ocv = estimate_ocv(voltage_v_, current_a_, cfg_);
  session_.last_ocv_v = ocv;

  bool decaying = false;
  if (state_ == SlotState::CV) {
    if (current_a_ >= kDecayBand * session_.cv_peak_current_a) {
      session_.cv_peak_current_a = std::max(session_.cv_peak_current_a, current_a_);
      session_.decay_start_current_a = current_a_;
      session_.decay_s = 0;
    } else {
      decaying = true;
      session_.decay_s += dt_s;
    }
  }

  // SoC w trakcie sesji nie maleje, żeby szum pomiaru nie dawał skoków w dół.
  if (decaying) {
    const float soc = soc_in_cv(session_.soc_at_decay_start, current_a_,
                                session_.decay_start_current_a, cfg_);
    session_.soc = std::max(session_.soc, soc);
  } else {
    session_.soc = std::max(session_.soc, soc_from_ocv(ocv));
    session_.soc_at_decay_start = session_.soc;
  }

  // Wstępna pojemność; capacity_reliable ustawia dopiero mark_full().
  const float cap = capacity_from_charge(session_.charged_mah, session_.soc_start, session_.soc);
  if (cap > 0) session_.capacity_mah = cap;

  session_.time_to_full_s = estimate_time_to_full(decaying);
}

int32_t SlotTracker::estimate_time_to_full(bool decaying) const {
  if (state_ == SlotState::Precharge) return -1;  // czasu ładowania wstępnego nie da się przewidzieć

  float t = 0;
  float tau = cfg_.cv_tau_default_s;
  if (decaying) {
    tau = estimate_cv_tau(session_.decay_start_current_a, current_a_, session_.decay_s, cfg_);
  } else {
    // Do początku spadku prądu: brakujący ładunek / prąd.
    const float cap = session_.capacity_mah > 0 ? session_.capacity_mah : cfg_.nominal_capacity_mah;
    const float soc_left = std::max(0.0f, cfg_.cv_entry_soc_percent - session_.soc);
    t += soc_left / 100.0f * cap / 1000.0f / current_a_ * 3600.0f;
  }
  t += cv_time_to_full_s(current_a_, tau, cfg_);
  return static_cast<int32_t>(t + 0.5f);
}

SlotStatus SlotTracker::status() const {
  SlotStatus st;
  st.state = state_;
  st.error = error_;
  st.voltage_v = voltage_v_;
  st.current_a = current_a_;
  st.completed_charges = counters_.completed_charges;
  st.equivalent_cycles = counters_.equivalent_cycles;

  if (session_.active) {
    st.charge_time_s = static_cast<uint32_t>(session_.charge_time_s);
    st.time_to_full_s = powered_ ? session_.time_to_full_s : -1;
    st.charged_mah = session_.charged_mah;
    st.soc_percent = session_.soc;
    st.capacity_mah = session_.capacity_mah;
    st.capacity_reliable = session_.capacity_reliable;
  } else if (state_ == SlotState::Full) {
    st.soc_percent = 100.0f;
    st.time_to_full_s = 0;
  } else if (state_ == SlotState::Idle) {
    st.soc_percent = idle_soc_;
  }
  return st;
}

bool SlotTracker::cell_present() const {
  return state_ != SlotState::Unknown && state_ != SlotState::Empty;
}

bool SlotTracker::charging() const {
  return state_ == SlotState::Precharge || state_ == SlotState::CC || state_ == SlotState::CV;
}

}  // namespace charge
