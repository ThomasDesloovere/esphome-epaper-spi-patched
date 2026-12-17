#include "epaper_weact_3c.h"

#include "esphome/core/log.h"

namespace esphome::epaper_spi {

ESPHOME_LOG_TAG(TAG, "epaper_weact_3c");

void EPaperWeAct3C::set_window_() {
  // For full screen refresh, we always start from (0,0)
  // The y_low_/y_high_ values track the dirty region for optimization,
  // but for display refresh we need to write from the beginning
  // PATCH: LOLIN-style window. Data entry 0x01 = X increment, Y decrement,
  // so the Y window runs from height-1 down to 0 and the Y counter starts
  // at height-1, matching the init sequence and the working reference.
  const uint16_t y_first = this->height_ - 1;  // window start (top scan line)

  this->cmd_data(0x44, {0x00, (uint8_t) ((this->width_ - 1) / 8)});

  // Set RAM Y address boundaries (0x45): start = height-1, end = 0
  this->cmd_data(0x45, {(uint8_t) (y_first & 0xFF), (uint8_t) (y_first >> 8), 0x00, 0x00});

  // Reset RAM X counter to start (0x4E) - 1 byte
  this->cmd_data(0x4E, {0x00});

  // Reset RAM Y counter to start (0x4F) - 2 bytes (LSB, MSB)
  this->cmd_data(0x4F, {(uint8_t) (y_first & 0xFF), (uint8_t) (y_first >> 8)});
}

bool HOT EPaperWeAct3C::transfer_data() {
  const uint32_t start_time = millis();
  const size_t half_buffer = this->buffer_length_ / 2u;

  // PATCH: LOLIN order — black/white plane (0x24) FIRST, then red (0x26).
  // Buffer layout: black plane at [0, half_buffer), red plane at [half_buffer, buffer_length_).
  if (this->current_data_index_ == 0) {
    ESP_LOGV(TAG, "transfer_data: sending BLACK buffer (0x24)");
    this->set_window_();  // Reset RAM X/Y counters to start position
    this->command(0x24);
  }
  if (this->current_data_index_ < half_buffer) {
    if (!this->send_buffer_range_(half_buffer, 0xFF, start_time))  // the panel wants 1=white
      return false;
    ESP_LOGV(TAG, "transfer_data: finished black buffer, sending RED buffer (0x26)");
    // Do NOT reset RAM counters here; the window counter wraps to start (LOLIN behavior)
    this->command(0x26);
    this->current_data_index_ = half_buffer;
  }
  if (!this->send_buffer_range_(this->buffer_length_, this->invert_red_ ? 0xFF : 0x00, start_time))
    return false;

  this->current_data_index_ = 0;
  ESP_LOGV(TAG, "transfer_data: completed (black=%u, red=%u bytes)", half_buffer, half_buffer);
  return true;
}

void EPaperWeAct3C::refresh_screen(bool partial) {
  // SSD1680 refresh sequence:
  // PATCH: with data entry 0x01 (Y decrement) the read counters must start at
  // the window start (height-1), like the LOLIN reference sets them.
  this->cmd_data(0x4E, {0x00});        // RAM X counter = 0 (1 byte)
  this->cmd_data(0x4F, {(uint8_t) ((this->height_ - 1) & 0xFF),
                        (uint8_t) ((this->height_ - 1) >> 8)});

  // Send UPDATE_FULL command (0x22) with display update control parameter
  // Both WeAct and waveshare reference use 0xF7: {0x22, 0xF7}
  // 0xF7 = Display update: Load temperature, Load LUT, Enable RAM content
  this->cmd_data(0x22, {0xF7});  // Command 0x22 with parameter 0xF7
  this->command(0x20);           // Activate display update

  // COMMAND TERMINATE FRAME READ WRITE (required by SSD1680)
  // Removed 0xFF based on working reference implementation
  // this->command(0xFF);
}

// PATCH: LOLIN never sends a separate power-on (0x22 0xF8); the 0xF7 refresh
// sequence powers the rails itself. Sending 0x22 twice back-to-back without
// delays is not something the working reference ever does.
void EPaperWeAct3C::power_on() {
  ESP_LOGD(TAG, "power_on: skipped (patched: LOLIN-faithful flow)");
}

// PATCH: LOLIN never powers off after a refresh either; the panel stays in
// normal standby, exactly like the working Arduino sketch leaves it.
void EPaperWeAct3C::power_off() {
  ESP_LOGD(TAG, "power_off: skipped (patched: LOLIN-faithful flow)");
}

// PATCH: fixed wait replacing the busy-line wait. A full 2.13" refresh takes
// ~15 s; only after it has completed may the driver send power-off.
bool EPaperWeAct3C::after_refresh() {
  const uint32_t now = millis();
  if (this->refresh_wait_start_ == 0) {
    this->refresh_wait_start_ = now;
    return false;
  }
  if (now - this->refresh_wait_start_ < REFRESH_WAIT_MS)
    return false;
  this->refresh_wait_start_ = 0;
  return true;
}

// PATCH: do NOT deep-sleep the panel. Deep sleep mode 1 can only be exited by
// a hardware reset, which this wiring cannot produce (panel RST is tied to the
// board reset). Leaving the controller in normal standby (power off only, as
// power_off() does) keeps it accepting commands, exactly like the reference
// Arduino implementation, which never sends 0x10.
void EPaperWeAct3C::deep_sleep() {
  ESP_LOGD(TAG, "Skipping deep sleep (patched: no busy/reset wire)");
}

}  // namespace esphome::epaper_spi
