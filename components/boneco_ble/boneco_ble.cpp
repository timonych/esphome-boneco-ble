#include "boneco_ble.h"

#ifdef USE_ESP32

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cmath>
#include "esphome/core/hal.h"
#include <string>
#include <vector>

#include "esphome/core/log.h"

#include <esp_bt_defs.h>
#include <esp_gatt_defs.h>
#include <esp_gattc_api.h>
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/select/select.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/core/time.h"
#include "esphome/components/switch/switch.h"
#include <mbedtls/aes.h>

namespace esphome {
namespace boneco_ble {

static const char *const TAG = "boneco_ble";
static const uint8_t GENERIC_DEVICE_SPEED_COUNT = 32;
static const uint8_t W400_DEVICE_SPEED_COUNT = 6;

static const char *const CHALLENGE_RESPONSE_SERVICE_UUID_STR = "fdce1236-1013-4120-b919-1dbb32a2d132";
static const char *const CHALLENGE_RESPONSE_CHAR_UUID_STR = "fdce2347-1013-4120-b919-1dbb32a2d132";
static const char *const STATE_SERVICE_UUID_STR = "fdce1234-1013-4120-b919-1dbb32a2d132";
static const char *const STATE_CHAR_UUID_STR = "fdce2345-1013-4120-b919-1dbb32a2d132";
static const char *const DEVICE_INFO_CHAR_UUID_STR = "fdce2346-1013-4120-b919-1dbb32a2d132";

static int hex_char_to_int_(char value) {
  if (value >= '0' && value <= '9')
    return value - '0';
  value = static_cast<char>(std::tolower(value));
  if (value >= 'a' && value <= 'f')
    return value - 'a' + 10;
  return -1;
}

static std::string bytes_to_hex_(const uint8_t *data, size_t length) {
  static const char kHexMap[] = "0123456789abcdef";
  std::string out;
  out.reserve(length * 2);
  for (size_t i = 0; i < length; i++) {
    out.push_back(kHexMap[(data[i] >> 4) & 0x0F]);
    out.push_back(kHexMap[data[i] & 0x0F]);
  }
  return out;
}

void BonecoBleDevice::set_device_key(const std::string &device_key) { this->device_key_ = device_key; }

void BonecoBleDevice::set_optimistic(bool optimistic) { this->optimistic_ = optimistic; }

void BonecoBleDevice::set_device_model(const std::string &device_model) {
  this->w400_mode_ = (device_model == "w400");
}

void BonecoBleDevice::register_number(BonecoBleNumber *number, uint8_t type) {
  number->set_parent(this);
  number->set_number_type(type);
  if (type == BonecoBleNumber::LED_MIN) this->min_led_number_ = number;
  else if (type == BonecoBleNumber::LED_MAX) this->max_led_number_ = number;
  else if (type == BonecoBleNumber::FAN_SPEED) this->fan_speed_number_ = number;
  else if (type == BonecoBleNumber::TARGET_HUMIDITY) this->target_humidity_number_ = number;
  this->publish_number_state_(number, type);
}
void BonecoBleDevice::register_switch(BonecoBleSwitch *entity, uint8_t type) {
  entity->set_parent(this);
  entity->set_switch_type(type);
  if (type == BonecoBleSwitch::CHILD_LOCK) {
    this->child_lock_switch_ = entity;
    entity->publish_state(this->has_last_state_ && ((this->last_state_[1] >> 2) & 1U));
  } else {
    this->power_switch_ = entity;
    entity->publish_state(this->state);
  }
}
void BonecoBleDevice::register_humidity_sensor(BonecoBleHumiditySensor *humidity_sensor) {
  this->humidity_sensor_ = humidity_sensor;
}
void BonecoBleDevice::register_temperature_sensor(BonecoBleHumiditySensor *temperature_sensor) {
  this->temperature_sensor_ = temperature_sensor;
}
void BonecoBleDevice::register_binary_sensor(BonecoBleBinarySensor *entity, uint8_t type) {
  entity->set_parent(this);
  entity->set_sensor_type(type);
  if (type == BonecoBleBinarySensor::NO_WATER) this->no_water_sensor_ = entity;
  else if (type == BonecoBleBinarySensor::HUM_PACK_ERROR) this->hum_pack_error_sensor_ = entity;
  else if (type == BonecoBleBinarySensor::BLE_CONNECTED) {
    this->ble_connected_sensor_ = entity;
    entity->publish_state(this->connected_);
  } else if (type == BonecoBleBinarySensor::DEVICE_INFO_AVAILABLE) {
    this->device_info_available_sensor_ = entity;
    entity->publish_state(this->device_info_available_);
  }
}

void BonecoBleDevice::publish_connection_state_() {
  if (this->ble_connected_sensor_ != nullptr)
    this->ble_connected_sensor_->publish_state(this->connected_);
  if (this->ble_connected_text_sensor_ != nullptr)
    this->ble_connected_text_sensor_->publish_state(this->connected_ ? "Connected" : "Disconnected");
}

void BonecoBleDevice::publish_device_info_state_() {
  if (this->device_info_available_sensor_ != nullptr)
    this->device_info_available_sensor_->publish_state(this->device_info_available_);
  if (this->device_info_available_text_sensor_ != nullptr)
    this->device_info_available_text_sensor_->publish_state(
        this->device_info_available_ ? "Available" : "Unavailable");
}
void BonecoBleDevice::register_mode_select(BonecoBleSelect *mode_select) {
  this->mode_select_ = mode_select;
  mode_select->set_parent(this);
}
void BonecoBleDevice::register_text_sensor(BonecoBleTextSensor *entity, uint8_t type) {
  switch (type) {
    case BonecoBleTextSensor::MAC_ADDRESS:
      this->mac_address_text_sensor_ = entity;
      if (this->connected_) {
        char address[18];
        std::snprintf(address, sizeof(address), "%02X:%02X:%02X:%02X:%02X:%02X",
                      this->remote_bda_[0], this->remote_bda_[1], this->remote_bda_[2],
                      this->remote_bda_[3], this->remote_bda_[4], this->remote_bda_[5]);
        entity->publish_state(address);
      }
      break;
    case BonecoBleTextSensor::SERIAL_NUMBER: this->serial_number_text_sensor_ = entity; break;
    case BonecoBleTextSensor::SOFTWARE_VERSION: this->software_version_text_sensor_ = entity; break;
    case BonecoBleTextSensor::HARDWARE_VERSION: this->hardware_version_text_sensor_ = entity; break;
    case BonecoBleTextSensor::NEXT_CLEANING: this->next_cleaning_text_sensor_ = entity; break;
    case BonecoBleTextSensor::NEXT_ISS_REPLACEMENT: this->next_iss_replacement_text_sensor_ = entity; break;
    case BonecoBleTextSensor::BLE_CONNECTED:
      this->ble_connected_text_sensor_ = entity;
      this->publish_connection_state_();
      break;
    case BonecoBleTextSensor::DEVICE_INFO_AVAILABLE:
      this->device_info_available_text_sensor_ = entity;
      this->publish_device_info_state_();
      break;
  }
}
void BonecoBleDevice::register_button(BonecoBleButton *entity, uint8_t type, time::RealTimeClock *clock) {
  entity->set_parent(this);
  entity->set_button_type(type);
  entity->set_clock(clock);
}
void BonecoBleDevice::reset_reminder(uint8_t type, time_t now) {
  if (!this->w400_mode_ || !this->has_last_state_ || !this->connected_ ||
      this->state_char_handle_ == 0 || now < 1609459200) {
    ESP_LOGW(TAG, "Cannot reset W400 reminder: device state, BLE connection, or system time is unavailable");
    return;
  }
  const uint32_t days = type == BonecoBleButton::CLEANING ? 14U : 365U;
  const uint32_t next_date = static_cast<uint32_t>(now) + days * 86400U;
  const size_t offset = type == BonecoBleButton::CLEANING ? 12U : 8U;
  for (size_t i = 0; i < 4; i++)
    this->last_state_[offset + i] = static_cast<uint8_t>((next_date >> (i * 8)) & 0xFF);
  this->send_fan_state_();
  const std::string date = ESPTime::from_epoch_local(next_date).strftime("%Y-%m-%d");
  BonecoBleTextSensor *entity = type == BonecoBleButton::CLEANING
      ? this->next_cleaning_text_sensor_ : this->next_iss_replacement_text_sensor_;
  if (entity != nullptr) entity->publish_state(date);
}
void BonecoBleDevice::set_child_lock(bool state) {
  if (!this->has_last_state_) {
    ESP_LOGW(TAG, "Cannot change child lock before receiving device state");
    return;
  }
  this->last_state_[1] = static_cast<uint8_t>((this->last_state_[1] & ~(1U << 2)) | ((state ? 1U : 0U) << 2));
  if (this->connected_ && this->state_char_handle_ != 0) this->send_fan_state_();
  if (this->child_lock_switch_ != nullptr) this->child_lock_switch_->publish_state(state);
}
void BonecoBleDevice::set_mode(uint8_t mode) {
  if (mode > 3) return;
  if (!this->w400_mode_ || !this->has_last_state_) {
    ESP_LOGW(TAG, "Cannot change operating mode: W400 state is not available");
    return;
  }
  this->last_state_[0] = static_cast<uint8_t>((this->last_state_[0] & ~(3U << 2)) | ((mode & 3U) << 2));
  static const char *const modes[] = {"manual", "auto", "baby", "sleep"};
  if (this->mode_select_ != nullptr) this->mode_select_->publish_state(modes[mode]);
  if (this->connected_ && this->state_char_handle_ != 0) this->send_fan_state_();
}
void BonecoBleDevice::publish_number_state_(BonecoBleNumber *number, uint8_t type) {
  if (number == nullptr) return;
  switch (type) {
    case BonecoBleNumber::LED_MIN: number->publish_state(this->min_led_brightness_); break;
    case BonecoBleNumber::LED_MAX: number->publish_state(this->max_led_brightness_); break;
    case BonecoBleNumber::FAN_SPEED: number->publish_state(std::max<int>(1, this->speed)); break;
    case BonecoBleNumber::TARGET_HUMIDITY: number->publish_state(this->target_humidity_); break;
  }
}
void BonecoBleDevice::set_number_value(uint8_t type, float value) {
  const uint8_t v = static_cast<uint8_t>(value);
  switch (type) {
    case BonecoBleNumber::LED_MIN: this->min_led_brightness_ = std::min<uint8_t>(v, this->max_led_brightness_); break;
    case BonecoBleNumber::LED_MAX: this->max_led_brightness_ = std::max<uint8_t>(v, this->min_led_brightness_); break;
    case BonecoBleNumber::FAN_SPEED: {
      const uint8_t speed = std::max<uint8_t>(1, std::min<uint8_t>(6, v));
      this->speed = speed;
      if (this->has_last_state_)
        // A manual speed change selects CUSTOM mode (status bits 2..3 = 0).
      this->last_state_[0] = static_cast<uint8_t>((this->last_state_[0] & 0x83) | ((speed & 7) << 4));
      break;
    }
    case BonecoBleNumber::TARGET_HUMIDITY:
      this->target_humidity_ = std::max<uint8_t>(30, std::min<uint8_t>(70, v));
      if (this->has_last_state_) {
        this->last_state_[2] = this->target_humidity_;
      }
      break;
  }
  BonecoBleNumber *entity = type == BonecoBleNumber::LED_MIN ? this->min_led_number_ :
      type == BonecoBleNumber::LED_MAX ? this->max_led_number_ :
      type == BonecoBleNumber::FAN_SPEED ? this->fan_speed_number_ : this->target_humidity_number_;
  this->publish_number_state_(entity, type);
  if (type == BonecoBleNumber::FAN_SPEED && this->mode_select_ != nullptr)
    this->mode_select_->publish_state("manual");
  if (this->connected_ && this->state_char_handle_ != 0) this->send_fan_state_();
}
void BonecoBleDevice::set_power(bool state) {
  if (state && this->speed == 0)
    this->speed = 1;
  if (this->connected_ && this->state_char_handle_ != 0)
    this->send_fan_state_(state, static_cast<uint8_t>(this->speed));
  this->state = state;
  if (this->power_switch_ != nullptr) this->power_switch_->publish_state(state);
  this->publish_number_state_(this->fan_speed_number_, BonecoBleNumber::FAN_SPEED);
  if (this->optimistic_) this->publish_fan_state_();
}
void BonecoBleDevice::loop() {
  if (!this->connected_ || !this->auth_ok_ || this->device_info_char_handle_ == 0) return;
  const uint32_t now = millis();
  if (this->info_read_pending_) {
    if (now - this->info_read_started_ms_ < 10000U) return;
    ESP_LOGW(TAG, "Device Info read timed out; scheduling retry");
    this->info_read_pending_ = false;
    this->info_read_interval_ms_ = 5000U;
  }
  if (this->last_info_read_ms_ != 0 && now - this->last_info_read_ms_ < this->info_read_interval_ms_) return;
  this->last_info_read_ms_ = now;
  this->info_read_started_ms_ = now;
  const esp_err_t err = esp_ble_gattc_read_char(this->gattc_if_, this->conn_id_, this->device_info_char_handle_, ESP_GATT_AUTH_REQ_NONE);
  if (err == ESP_OK) {
    this->info_read_pending_ = true;
  } else {
    this->info_read_pending_ = false;
    this->info_read_interval_ms_ = 5000U;
    ESP_LOGW(TAG, "Failed to request Device Info, err=%d; retrying soon", err);
  }
}



void BonecoBleDevice::setup() {
  this->device_key_ok_ = this->parse_device_key_();
  if (!this->parse_uuid_(DEVICE_INFO_CHAR_UUID_STR, &this->device_info_char_uuid_) ||
      !this->parse_uuid_(CHALLENGE_RESPONSE_SERVICE_UUID_STR, &this->auth_service_uuid_) ||
      !this->parse_uuid_(CHALLENGE_RESPONSE_CHAR_UUID_STR, &this->auth_char_uuid_) ||
      !this->parse_uuid_(STATE_SERVICE_UUID_STR, &this->state_service_uuid_) ||
      !this->parse_uuid_(STATE_CHAR_UUID_STR, &this->state_char_uuid_)) {
    ESP_LOGE(TAG, "Failed to parse UUID constants");
  }
}

void BonecoBleDevice::dump_config() {
  ESP_LOGCONFIG(TAG, "Boneco BLE Fan:");
  ESP_LOGCONFIG(TAG, "  Device key: %s", this->device_key_ok_ ? "set" : "invalid");
  ESP_LOGCONFIG(TAG, "  Optimistic: %s", this->optimistic_ ? "true" : "false");
  ESP_LOGCONFIG(TAG, "  Device model: %s", this->w400_mode_ ? "W400" : "generic");
  ESP_LOGCONFIG(TAG, "  LED brightness: min=%u%% max=%u%%", this->min_led_brightness_, this->max_led_brightness_);
}

void BonecoBleDevice::register_fan_entity(BonecoBleFanEntity *entity) {
  this->fan_entity_ = entity;
  entity->set_parent(this);
  this->publish_fan_state_();
}
void BonecoBleDevice::publish_fan_state_() {
  if (this->fan_entity_ == nullptr) return;
  this->fan_entity_->set_device_state(this->state, static_cast<uint8_t>(this->speed));
  this->fan_entity_->publish_state();
}
void BonecoBleDevice::control_fan(bool next_state, uint8_t next_speed) {
  if (next_speed > this->get_speed_count_()) next_speed = this->get_speed_count_();
  if (next_state && next_speed == 0) next_speed = 1;
  if (this->connected_ && this->state_char_handle_ != 0) this->send_fan_state_(next_state, next_speed);
  else ESP_LOGW(TAG, "Not connected, skipping write");
  if (this->optimistic_) {
    this->state = next_state;
    this->speed = next_speed;
    this->publish_fan_state_();
  }
}
fan::FanTraits BonecoBleFanEntity::get_traits() {
  auto traits = fan::FanTraits();
  traits.set_speed(true);
  traits.set_supported_speed_count(this->parent_ != nullptr ? this->parent_->get_speed_count_() : 6);
  traits.set_direction(false);
  traits.set_oscillation(false);
  return traits;
}
void BonecoBleFanEntity::control(const fan::FanCall &call) {
  if (this->parent_ == nullptr) return;
  bool next_state = this->state;
  uint8_t next_speed = static_cast<uint8_t>(this->speed);
  if (call.get_state().has_value()) next_state = *call.get_state();
  if (call.get_speed().has_value()) next_speed = static_cast<uint8_t>(*call.get_speed());
  this->parent_->control_fan(next_state, next_speed);
}

void BonecoBleDevice::gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                                       esp_ble_gattc_cb_param_t *param) {
  switch (event) {
    case ESP_GATTC_OPEN_EVT: {
      if (param->open.status != ESP_GATT_OK) {
        ESP_LOGW(TAG, "Failed to open connection, status=%d", param->open.status);
        return;
      }
      this->gattc_if_ = gattc_if;
      this->conn_id_ = param->open.conn_id;
      this->connected_ = true;
      this->publish_connection_state_();
      this->info_read_pending_ = false;
      this->last_info_read_ms_ = 0;
      this->info_read_interval_ms_ = 30000U;
      std::memcpy(this->remote_bda_, param->open.remote_bda, sizeof(this->remote_bda_));
      if (this->mac_address_text_sensor_ != nullptr) {
        char address[18];
        std::snprintf(address, sizeof(address), "%02X:%02X:%02X:%02X:%02X:%02X",
                      this->remote_bda_[0], this->remote_bda_[1], this->remote_bda_[2],
                      this->remote_bda_[3], this->remote_bda_[4], this->remote_bda_[5]);
        this->mac_address_text_sensor_->publish_state(address);
      }
      this->reset_handles_();
      esp_ble_gattc_search_service(this->gattc_if_, this->conn_id_, nullptr);
      break;
    }
    case ESP_GATTC_DISCONNECT_EVT: {
      this->connected_ = false;
      this->info_read_pending_ = false;
      this->device_info_available_ = false;
      this->publish_device_info_state_();
      this->publish_connection_state_();
      this->reset_handles_();
      break;
    }
    case ESP_GATTC_SEARCH_RES_EVT: {
      const auto &uuid = param->search_res.srvc_id.uuid;
      if (uuid_equals_(uuid, this->auth_service_uuid_)) {
        this->auth_service_start_handle_ = param->search_res.start_handle;
        this->auth_service_end_handle_ = param->search_res.end_handle;
      } else if (uuid_equals_(uuid, this->state_service_uuid_)) {
        this->state_service_start_handle_ = param->search_res.start_handle;
        this->state_service_end_handle_ = param->search_res.end_handle;
      }
      break;
    }
    case ESP_GATTC_SEARCH_CMPL_EVT: {
      if (this->auth_service_start_handle_ != 0) {
        if (this->discover_characteristic_(this->auth_service_start_handle_, this->auth_service_end_handle_,
                                           this->auth_char_uuid_, &this->auth_char_handle_)) {
          this->register_notifications_(this->auth_char_handle_);
        }
      }
      if (this->state_service_start_handle_ != 0) {
        if (this->discover_characteristic_(this->state_service_start_handle_, this->state_service_end_handle_,
                                           this->state_char_uuid_, &this->state_char_handle_)) {
          this->register_notifications_(this->state_char_handle_);
        }
        this->discover_characteristic_(this->state_service_start_handle_, this->state_service_end_handle_,
                                       this->device_info_char_uuid_, &this->device_info_char_handle_);
      }
      break;
    }
    case ESP_GATTC_REG_FOR_NOTIFY_EVT: {
      if (param->reg_for_notify.status != ESP_GATT_OK) {
        ESP_LOGW(TAG, "Notify registration failed, status=%d", param->reg_for_notify.status);
        break;
      }
      this->enable_notifications_(param->reg_for_notify.handle);
      break;
    }
    case ESP_GATTC_READ_CHAR_EVT: {
      if (param->read.handle != this->device_info_char_handle_) break;
      this->info_read_pending_ = false;
      if (param->read.status != ESP_GATT_OK || param->read.value == nullptr || param->read.value_len < 4) {
        this->info_read_interval_ms_ = 5000U;
        this->device_info_available_ = false;
        this->publish_device_info_state_();
        ESP_LOGW(TAG, "Device Info read failed: status=%d, length=%u; retrying soon",
                 param->read.status, static_cast<unsigned>(param->read.value_len));
        break;
      }
      this->info_read_interval_ms_ = 30000U;
      if (!this->device_info_available_) {
        this->device_info_available_ = true;
        this->publish_device_info_state_();
      }
      ESP_LOGV(TAG, "Device Info received: %u bytes", static_cast<unsigned>(param->read.value_len));
      const uint8_t temperature = param->read.value[2];
      const uint8_t humidity = param->read.value[3];
      if (this->temperature_sensor_ != nullptr)
        this->temperature_sensor_->publish_state(temperature == 0xFF ? NAN : static_cast<float>(temperature));
      if (this->humidity_sensor_ != nullptr)
        this->humidity_sensor_->publish_state(humidity == 0xFF ? NAN : static_cast<float>(humidity));
      const uint8_t flags = param->read.value[1];
      if (this->no_water_sensor_ != nullptr)
        this->no_water_sensor_->publish_state((flags & (1U << 3)) != 0);
      if (this->hum_pack_error_sensor_ != nullptr)
        this->hum_pack_error_sensor_->publish_state((flags & (1U << 7)) != 0);
      if (param->read.value_len >= 19) {
        uint64_t serial = 0;
        for (size_t i = 0; i < 6; i++)
          serial |= static_cast<uint64_t>(param->read.value[8 + i]) << (i * 8);
        if (this->serial_number_text_sensor_ != nullptr)
          this->serial_number_text_sensor_->publish_state(std::to_string(serial));
        const uint8_t software_high = param->read.value[17];
        const uint8_t software_low = param->read.value[16];
        char software[16];
        std::snprintf(software, sizeof(software), "%u.%u%u%u",
                      (software_high >> 4) & 0x0F, software_high & 0x0F,
                      (software_low >> 4) & 0x0F, software_low & 0x0F);
        if (this->software_version_text_sensor_ != nullptr)
          this->software_version_text_sensor_->publish_state(software);
        const uint8_t hardware = param->read.value[18];
        char hardware_version[8];
        if (hardware == 0) {
          std::snprintf(hardware_version, sizeof(hardware_version), "1.0");
        } else {
          std::snprintf(hardware_version, sizeof(hardware_version), "%u.%u",
                        (hardware >> 4) & 0x0F, hardware & 0x0F);
        }
        if (this->hardware_version_text_sensor_ != nullptr)
          this->hardware_version_text_sensor_->publish_state(hardware_version);
      }
      break;
    }
    case ESP_GATTC_NOTIFY_EVT: {
      if (param->notify.value == nullptr || param->notify.value_len == 0)
        break;
      if (param->notify.handle == this->auth_char_handle_) {
        this->handle_auth_notify_(param->notify.value, param->notify.value_len);
      } else if (param->notify.handle == this->state_char_handle_) {
        this->handle_state_notify_(param->notify.value, param->notify.value_len);
      }
      break;
    }
    default:
      break;
  }
}

void BonecoBleDevice::send_fan_state_() {
  this->send_fan_state_(this->state, static_cast<uint8_t>(this->speed));
}

void BonecoBleDevice::send_fan_state_(bool state, uint8_t speed) {
  uint8_t buffer[20];
  if (this->has_last_state_) {
    std::copy(this->last_state_.begin(), this->last_state_.end(), buffer);
  } else {
    std::memset(buffer, 0, sizeof(buffer));
    if (this->w400_mode_) {
      buffer[0] = static_cast<uint8_t>(((speed & 0x07) << 4) | (1U << 2) | 1U);
      buffer[2] = this->target_humidity_;
    }
  }

  const uint8_t device_speed = this->to_device_speed_(speed);
  if (this->w400_mode_) {
    // W400 stores fan_level in bits 4..6. Preserve the remaining mode/status bits.
    buffer[0] = static_cast<uint8_t>((buffer[0] & 0x8F) | ((device_speed & 0x07) << 4));
  } else {
    // F225/F235 use the low seven bits as the speed value.
    buffer[0] = device_speed & 0x7F;
  }

  // Power state is bit 3 of byte 1; retain the other device flags.
  buffer[1] = static_cast<uint8_t>((buffer[1] & ~(1U << 3)) | ((state ? 1U : 0U) << 3));

  // LED brightness occupies the final two bytes of the state packet.
  buffer[18] = this->min_led_brightness_;
  buffer[19] = this->max_led_brightness_;

  std::copy(std::begin(buffer), std::end(buffer), this->last_state_.begin());
  this->has_last_state_ = true;
  this->write_value_(this->state_char_handle_, buffer, sizeof(buffer));
}

// A challenge-response mechanism is used and can be observed by noting seemingly random payloads going
// back and forth. 
// 
// We already obtained the static device key. Broadcasting identical spoof challenges to a known-good
// client shows identical responses for a given payload, which indicates a deterministic symmetric cipher.
// The key is stable and 128 bits in size, and the variable part of the response (ignoring the wrapper)
// is also 128 bits. This strongly suggests a 128-bit block cipher; in all probability AES-ECB, which is
// common on BLE devices with basic chipsets.
void BonecoBleDevice::handle_auth_notify_(const uint8_t *data, uint16_t length) {
  if (length < 1)
    return;

  // Auth notifications carry either the challenge (0x01) or the acknowledgement (0x04).
  uint8_t first = data[0];
  if (first == 0x01) {
    if (!this->device_key_ok_) {
      ESP_LOGE(TAG, "Device key missing or invalid; cannot respond to challenge");
      return;
    }
    if (length < 18) {
      ESP_LOGW(TAG, "Challenge payload too short");
      return;
    }
    // All challenge packets begin with 0x01 and expect a 20-byte response packet.
    ESP_LOGI(TAG, "Challenge received: %s", bytes_to_hex_(data, length).c_str());

    uint8_t response[20];
    std::memset(response, 0, sizeof(response));
    // 0x03 0x01 appears to mark that this as a challenge response.
    response[0] = 0x03;
    response[1] = 0x01;

    uint8_t input[16];
    std::memcpy(input, data + 2, sizeof(input));

    // Naively encrypting the whole challenge as received from the device with
    // the device key did not yield the expected result compared against actual
    // captured and working challenge/response.
    //
    // There was obviously either some extra transformation applied along the
    // way (at first, I thought it was the key that was transformed) that I was
    // missing, or it's not even ECB. It turned out to be the former.
    //
    // This thing almost had me give up on my interop dream by making me think
    // my punt on AES/ECB was wrong all along. In the end a hopeful effort to
    // try all sorts of different pads and truncations (based on what I saw in
    // the wild for "app layer BLE auth") via a script delivered a eureeka!!
    //
    // The last byte within the challenge is always swapped with 0x01 before
    // being inputted into the block cipher.
    input[15] = 0x01;


    uint8_t output[16];
    mbedtls_aes_context aes_ctx;
    mbedtls_aes_init(&aes_ctx);
    // Challenge response uses AES-128 ECB with the device key.
    mbedtls_aes_setkey_enc(&aes_ctx, this->device_key_bytes_.data(), 128);
    mbedtls_aes_crypt_ecb(&aes_ctx, MBEDTLS_AES_ENCRYPT, input, output);
    mbedtls_aes_free(&aes_ctx);

    // Copy the cipher output into the response payload.
    std::memcpy(response + 2, output, sizeof(output));
    ESP_LOGI(TAG, "Sending challenge response: %s", bytes_to_hex_(response, sizeof(response)).c_str());
    this->write_value_(this->auth_char_handle_, response, sizeof(response));
  } 

  // 0x04 seems to mean an acknowledgement of our challenge response. You get it back wether your challenge
  // response was right or wrong.
  else if (first == 0x04) {
    // The second byte being 0x002 seems to mean "correct". If its not that I just assume is some kind of failure.
    // Probably there's meaning behind the other values but I have no idea.
    if (length >= 3 && data[2] == 0x02) {
      this->auth_ok_ = true;
      ESP_LOGI(TAG, "Auth successful: %s", bytes_to_hex_(data, length).c_str());
    } else {
      ESP_LOGE(TAG, "Auth failed: %s", bytes_to_hex_(data, length).c_str());
    }
  } else {
    ESP_LOGW(TAG, "Unknown auth response: %s", bytes_to_hex_(data, length).c_str());
  }
}

void BonecoBleDevice::handle_state_notify_(const uint8_t *data, uint16_t length) {
  if (length < 2)
    return;

  const size_t copy_length = std::min(static_cast<size_t>(length), this->last_state_.size());
  std::copy_n(data, copy_length, this->last_state_.begin());
  this->has_last_state_ = true;
  if (this->w400_mode_ && length >= 16) {
    const uint32_t iss_timestamp = static_cast<uint32_t>(data[8]) |
        (static_cast<uint32_t>(data[9]) << 8) | (static_cast<uint32_t>(data[10]) << 16) |
        (static_cast<uint32_t>(data[11]) << 24);
    const uint32_t clean_timestamp = static_cast<uint32_t>(data[12]) |
        (static_cast<uint32_t>(data[13]) << 8) | (static_cast<uint32_t>(data[14]) << 16) |
        (static_cast<uint32_t>(data[15]) << 24);
    if (this->next_iss_replacement_text_sensor_ != nullptr) {
      this->next_iss_replacement_text_sensor_->publish_state(
          iss_timestamp == 0 || iss_timestamp == 0xFFFFFFFFU ? "" :
          ESPTime::from_epoch_local(iss_timestamp).strftime("%Y-%m-%d"));
    }
    if (this->next_cleaning_text_sensor_ != nullptr) {
      this->next_cleaning_text_sensor_->publish_state(
          clean_timestamp == 0 || clean_timestamp == 0xFFFFFFFFU ? "" :
          ESPTime::from_epoch_local(clean_timestamp).strftime("%Y-%m-%d"));
    }
  }
  if (this->w400_mode_ && length >= 3) {
    this->target_humidity_ = std::max<uint8_t>(30, std::min<uint8_t>(70, data[2]));
    this->publish_number_state_(this->target_humidity_number_, BonecoBleNumber::TARGET_HUMIDITY);
    if (this->mode_select_ != nullptr) {
      static const char *const modes[] = {"manual", "auto", "baby", "sleep"};
      this->mode_select_->publish_state(modes[(data[0] >> 2) & 0x03]);
    }
  }

  // W400 stores its three-bit fan_level in bits 4..6; F225/F235 use bits 0..6.
  uint8_t device_speed = this->w400_mode_ ? static_cast<uint8_t>((data[0] >> 4) & 0x07)
                                          : static_cast<uint8_t>(data[0] & 0x7F);
  if (device_speed > this->get_speed_count_())
    device_speed = this->get_speed_count_();
  uint8_t fan_level = this->from_device_speed_(device_speed);

  if (length >= this->last_state_.size()) {
    this->min_led_brightness_ = std::min<uint8_t>(data[18], 100);
    this->max_led_brightness_ =
        std::max<uint8_t>(this->min_led_brightness_, std::min<uint8_t>(data[19], 100));
    if (this->min_led_number_ != nullptr)
      this->min_led_number_->publish_state(this->min_led_brightness_);
    if (this->max_led_number_ != nullptr)
      this->max_led_number_->publish_state(this->max_led_brightness_);
  }

  // Power state correlates with byte 1, bit 3 (0-indexed).
  bool is_on = ((data[1] >> 3) & 0x01) == 1;
  if (this->child_lock_switch_ != nullptr)
    this->child_lock_switch_->publish_state((data[1] & (1U << 2)) != 0);

  // Note there's more in there which I haven't looked into yet.

  bool changed = (this->state != is_on) || (static_cast<uint8_t>(this->speed) != fan_level);
  this->state = is_on;
  this->speed = fan_level;
  if (this->power_switch_ != nullptr) this->power_switch_->publish_state(is_on);
  this->publish_number_state_(this->fan_speed_number_, BonecoBleNumber::FAN_SPEED);
  if (changed) {
    this->publish_fan_state_();
  }
}

bool BonecoBleDevice::parse_device_key_() {
  if (this->device_key_.size() != 32) {
    ESP_LOGE(TAG, "Device key must be 32 hex characters");
    return false;
  }
  for (size_t i = 0; i < 16; i++) {
    int hi = hex_char_to_int_(this->device_key_[2 * i]);
    int lo = hex_char_to_int_(this->device_key_[2 * i + 1]);
    if (hi < 0 || lo < 0) {
      ESP_LOGE(TAG, "Device key contains non-hex characters");
      return false;
    }
    this->device_key_bytes_[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return true;
}

bool BonecoBleDevice::parse_uuid_(const char *uuid_str, esp_bt_uuid_t *out) {
  if (uuid_str == nullptr || out == nullptr)
    return false;

  std::string hex;
  hex.reserve(32);
  for (size_t i = 0; uuid_str[i] != '\0'; i++) {
    char c = uuid_str[i];
    if (c == '-')
      continue;
    hex.push_back(c);
  }
  if (hex.size() != 32)
    return false;

  out->len = ESP_UUID_LEN_128;
  for (size_t i = 0; i < 16; i++) {
    int hi = hex_char_to_int_(hex[2 * i]);
    int lo = hex_char_to_int_(hex[2 * i + 1]);
    if (hi < 0 || lo < 0)
      return false;
    out->uuid.uuid128[15 - i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return true;
}

bool BonecoBleDevice::uuid_equals_(const esp_bt_uuid_t &a, const esp_bt_uuid_t &b) {
  if (a.len != b.len)
    return false;
  switch (a.len) {
    case ESP_UUID_LEN_16:
      return a.uuid.uuid16 == b.uuid.uuid16;
    case ESP_UUID_LEN_32:
      return a.uuid.uuid32 == b.uuid.uuid32;
    case ESP_UUID_LEN_128:
      return std::memcmp(a.uuid.uuid128, b.uuid.uuid128, ESP_UUID_LEN_128) == 0;
    default:
      return false;
  }
}

uint8_t BonecoBleDevice::get_speed_count_() const {
  return this->w400_mode_ ? W400_DEVICE_SPEED_COUNT : GENERIC_DEVICE_SPEED_COUNT;
}

uint8_t BonecoBleDevice::to_device_speed_(uint8_t speed) const {
  return std::min(speed, this->get_speed_count_());
}

uint8_t BonecoBleDevice::from_device_speed_(uint8_t speed) const {
  return std::min(speed, this->get_speed_count_());
}

void BonecoBleNumber::control(float value) {
  if (this->parent_ != nullptr)
    this->parent_->set_number_value(this->type_, value);
}

void BonecoBleSwitch::write_state(bool state) {
  if (this->parent_ == nullptr) return;
  if (this->type_ == CHILD_LOCK) this->parent_->set_child_lock(state);
  else this->parent_->set_power(state);
}

void BonecoBleButton::press_action() {
  if (this->parent_ == nullptr || this->clock_ == nullptr) return;
  this->parent_->reset_reminder(this->type_, this->clock_->timestamp_now());
}

void BonecoBleSelect::control(const std::string &value) {
  if (this->parent_ == nullptr) return;
  if (value == "manual") this->parent_->set_mode(0);
  else if (value == "auto") this->parent_->set_mode(1);
  else if (value == "baby") this->parent_->set_mode(2);
  else if (value == "sleep") this->parent_->set_mode(3);
}

void BonecoBleDevice::reset_handles_() {
  this->auth_service_start_handle_ = 0;
  this->auth_service_end_handle_ = 0;
  this->state_service_start_handle_ = 0;
  this->state_service_end_handle_ = 0;
  this->auth_char_handle_ = 0;
  this->state_char_handle_ = 0;
  this->device_info_char_handle_ = 0;
  this->auth_ok_ = false;
}

bool BonecoBleDevice::discover_characteristic_(uint16_t start_handle, uint16_t end_handle,
                                            const esp_bt_uuid_t &char_uuid, uint16_t *out_handle) {
  if (start_handle == 0 || end_handle == 0)
    return false;

  uint16_t count = 0;
  if (esp_ble_gattc_get_attr_count(this->gattc_if_, this->conn_id_, ESP_GATT_DB_CHARACTERISTIC, start_handle,
                                   end_handle, 0, &count) != ESP_GATT_OK ||
      count == 0) {
    ESP_LOGW(TAG, "No characteristics found in service range");
    return false;
  }

  std::vector<esp_gattc_char_elem_t> result(count);
  if (esp_ble_gattc_get_char_by_uuid(this->gattc_if_, this->conn_id_, start_handle, end_handle, char_uuid,
                                     result.data(), &count) != ESP_GATT_OK ||
      count == 0) {
    ESP_LOGW(TAG, "Characteristic not found");
    return false;
  }

  *out_handle = result[0].char_handle;
  return true;
}

void BonecoBleDevice::register_notifications_(uint16_t char_handle) {
  if (!this->connected_ || char_handle == 0)
    return;
  esp_err_t err = esp_ble_gattc_register_for_notify(this->gattc_if_, this->remote_bda_, char_handle);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Failed to register for notify, err=%d", err);
  }
}

void BonecoBleDevice::enable_notifications_(uint16_t char_handle) {
  esp_bt_uuid_t cccd_uuid{};
  cccd_uuid.len = ESP_UUID_LEN_16;
  cccd_uuid.uuid.uuid16 = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;

  uint16_t count = 1;
  esp_gattc_descr_elem_t descr_elem{};
  if (esp_ble_gattc_get_descr_by_char_handle(this->gattc_if_, this->conn_id_, char_handle, cccd_uuid, &descr_elem,
                                             &count) != ESP_GATT_OK ||
      count == 0) {
    ESP_LOGW(TAG, "CCCD descriptor not found for handle=%u", char_handle);
    return;
  }

  uint8_t notify_en[2] = {0x01, 0x00};
  esp_err_t err = esp_ble_gattc_write_char_descr(this->gattc_if_, this->conn_id_, descr_elem.handle,
                                                 sizeof(notify_en), notify_en, ESP_GATT_WRITE_TYPE_RSP,
                                                 ESP_GATT_AUTH_REQ_NONE);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Failed to enable notifications, err=%d", err);
  }
}

void BonecoBleDevice::write_value_(uint16_t char_handle, const uint8_t *data, size_t length) {
  if (!this->connected_ || char_handle == 0)
    return;

  esp_err_t err =
      esp_ble_gattc_write_char(this->gattc_if_, this->conn_id_, char_handle, length, const_cast<uint8_t *>(data),
                               ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Write failed, err=%d", err);
  }
}

}  // namespace boneco_ble
}  // namespace esphome

#endif  // USE_ESP32
