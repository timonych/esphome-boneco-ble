#pragma once

#ifdef USE_ESP32

#include <array>
#include <cstdint>
#include <string>

#include "esphome/components/ble_client/ble_client.h"
#include "esphome/components/fan/fan.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/button/button.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/components/select/select.h"
#include "esphome/components/number/number.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/core/component.h"

namespace esphome {
namespace boneco_ble {

class BonecoBleNumber;
class BonecoBleSwitch;
class BonecoBleHumiditySensor;
class BonecoBleBinarySensor;
class BonecoBleSelect;
class BonecoBleTextSensor;
class BonecoBleButton;

class BonecoBleFanEntity;

class BonecoBleDevice : public Component, public ble_client::BLEClientNode {
 public:
  void set_device_key(const std::string &device_key);
  void set_optimistic(bool optimistic);
  void set_device_model(const std::string &device_model);
  void register_number(BonecoBleNumber *number, uint8_t type);
  void register_switch(BonecoBleSwitch *entity, uint8_t type);
  void register_humidity_sensor(BonecoBleHumiditySensor *humidity_sensor);
  void register_temperature_sensor(BonecoBleHumiditySensor *temperature_sensor);
  void register_binary_sensor(BonecoBleBinarySensor *entity, uint8_t type);
  void publish_connection_state_();
  void publish_device_info_state_();
  void register_mode_select(BonecoBleSelect *mode_select);
  void register_text_sensor(BonecoBleTextSensor *entity, uint8_t type);
  void register_button(BonecoBleButton *entity, uint8_t type, time::RealTimeClock *clock);
  void reset_reminder(uint8_t type, time_t now);
  void set_child_lock(bool state);
  void set_mode(uint8_t mode);
  void set_number_value(uint8_t type, float value);
  void set_power(bool state);
  void register_fan_entity(BonecoBleFanEntity *entity);
  void control_fan(bool state, uint8_t speed);
  void publish_fan_state_();
  void publish_number_state_(BonecoBleNumber *number, uint8_t type);
  void loop() override;

  void setup() override;
  void dump_config() override;

  void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                           esp_ble_gattc_cb_param_t *param) override;

 protected:
  void send_fan_state_();
  void send_fan_state_(bool state, uint8_t speed);
  void handle_auth_notify_(const uint8_t *data, uint16_t length);
  void handle_state_notify_(const uint8_t *data, uint16_t length);
  uint8_t to_device_speed_(uint8_t speed) const;
  uint8_t from_device_speed_(uint8_t speed) const;
  uint8_t get_speed_count_() const;

  bool parse_device_key_();
  bool parse_uuid_(const char *uuid_str, esp_bt_uuid_t *out);
  static bool uuid_equals_(const esp_bt_uuid_t &a, const esp_bt_uuid_t &b);

  void reset_handles_();
  bool discover_characteristic_(uint16_t start_handle, uint16_t end_handle, const esp_bt_uuid_t &char_uuid,
                                uint16_t *out_handle);
  void register_notifications_(uint16_t char_handle);
  void enable_notifications_(uint16_t char_handle);
  void write_value_(uint16_t char_handle, const uint8_t *data, size_t length);

  friend class BonecoBleFanEntity;
  bool state{false};
  int speed{1};
  BonecoBleFanEntity *fan_entity_{nullptr};
  std::string device_key_;
  std::array<uint8_t, 16> device_key_bytes_{};
  bool device_key_ok_{false};
  bool optimistic_{false};
  bool w400_mode_{false};
  uint8_t min_led_brightness_{4};
  uint8_t max_led_brightness_{100};
  std::array<uint8_t, 20> last_state_{};
  bool has_last_state_{false};
  BonecoBleNumber *min_led_number_{nullptr};
  BonecoBleNumber *max_led_number_{nullptr};
  BonecoBleBinarySensor *no_water_sensor_{nullptr};
  BonecoBleBinarySensor *hum_pack_error_sensor_{nullptr};
  BonecoBleBinarySensor *ble_connected_sensor_{nullptr};
  BonecoBleBinarySensor *device_info_available_sensor_{nullptr};
  BonecoBleSelect *mode_select_{nullptr};
  BonecoBleTextSensor *mac_address_text_sensor_{nullptr};
  BonecoBleTextSensor *serial_number_text_sensor_{nullptr};
  BonecoBleTextSensor *software_version_text_sensor_{nullptr};
  BonecoBleTextSensor *hardware_version_text_sensor_{nullptr};
  BonecoBleTextSensor *next_cleaning_text_sensor_{nullptr};
  BonecoBleTextSensor *next_iss_replacement_text_sensor_{nullptr};
  BonecoBleTextSensor *ble_connected_text_sensor_{nullptr};
  BonecoBleTextSensor *device_info_available_text_sensor_{nullptr};

  esp_gatt_if_t gattc_if_{ESP_GATT_IF_NONE};
  uint16_t conn_id_{0};
  bool connected_{false};
  esp_bd_addr_t remote_bda_{};

  esp_bt_uuid_t auth_service_uuid_{};
  esp_bt_uuid_t auth_char_uuid_{};
  esp_bt_uuid_t state_service_uuid_{};
  esp_bt_uuid_t state_char_uuid_{};
  esp_bt_uuid_t device_info_char_uuid_{};

  uint16_t auth_service_start_handle_{0};
  uint16_t auth_service_end_handle_{0};
  uint16_t state_service_start_handle_{0};
  uint16_t state_service_end_handle_{0};

  uint16_t auth_char_handle_{0};
  uint16_t state_char_handle_{0};
  uint16_t device_info_char_handle_{0};
  bool auth_ok_{false};
  uint32_t last_info_read_ms_{0};
  uint32_t info_read_started_ms_{0};
  uint32_t info_read_interval_ms_{30000};
  bool info_read_pending_{false};
  bool device_info_available_{false};
  uint8_t target_humidity_{50};
  BonecoBleNumber *fan_speed_number_{nullptr};
  BonecoBleNumber *target_humidity_number_{nullptr};
  BonecoBleSwitch *power_switch_{nullptr};
  BonecoBleSwitch *child_lock_switch_{nullptr};
  BonecoBleHumiditySensor *humidity_sensor_{nullptr};
  BonecoBleHumiditySensor *temperature_sensor_{nullptr};
};

class BonecoBleFanEntity : public fan::Fan {
 public:
  void set_parent(BonecoBleDevice *parent) { this->parent_ = parent; }
  void set_device_state(bool state, uint8_t speed) { this->state = state; this->speed = speed; }
  fan::FanTraits get_traits() override;
  void control(const fan::FanCall &call) override;
 protected:
  BonecoBleDevice *parent_{nullptr};
};

class BonecoBleNumber : public number::Number {
 public:
  enum Type : uint8_t { LED_MIN, LED_MAX, FAN_SPEED, TARGET_HUMIDITY };
  void set_parent(BonecoBleDevice *parent) { this->parent_ = parent; }
  void set_number_type(uint8_t type) { this->type_ = type; }
  void control(float value) override;
 protected:
  BonecoBleDevice *parent_{nullptr};
  uint8_t type_{LED_MIN};
};

class BonecoBleSwitch : public switch_::Switch {
 public:
  enum Type : uint8_t { POWER, CHILD_LOCK };
  void set_parent(BonecoBleDevice *parent) { this->parent_ = parent; }
  void set_switch_type(uint8_t type) { this->type_ = type; }
  void write_state(bool state) override;
 protected:
  BonecoBleDevice *parent_{nullptr};
  uint8_t type_{POWER};
};

class BonecoBleHumiditySensor : public sensor::Sensor {};

class BonecoBleBinarySensor : public binary_sensor::BinarySensor {
 public:
  enum Type : uint8_t { NO_WATER, HUM_PACK_ERROR, BLE_CONNECTED, DEVICE_INFO_AVAILABLE };
  void set_parent(BonecoBleDevice *parent) { this->parent_ = parent; }
  void set_sensor_type(uint8_t type) { this->type_ = type; }
 protected:
  BonecoBleDevice *parent_{nullptr};
  uint8_t type_{NO_WATER};
};

class BonecoBleTextSensor : public text_sensor::TextSensor {
 public:
  enum Type : uint8_t { MAC_ADDRESS, SERIAL_NUMBER, SOFTWARE_VERSION, HARDWARE_VERSION, NEXT_CLEANING, NEXT_ISS_REPLACEMENT, BLE_CONNECTED, DEVICE_INFO_AVAILABLE };
};

class BonecoBleButton : public button::Button {
 public:
  enum Type : uint8_t { CLEANING, ISS_REPLACEMENT };
  void set_parent(BonecoBleDevice *parent) { this->parent_ = parent; }
  void set_button_type(uint8_t type) { this->type_ = type; }
  void set_clock(time::RealTimeClock *clock) { this->clock_ = clock; }
 protected:
  void press_action() override;
  BonecoBleDevice *parent_{nullptr};
  time::RealTimeClock *clock_{nullptr};
  uint8_t type_{CLEANING};
};

class BonecoBleSelect : public select::Select {
 public:
  void set_parent(BonecoBleDevice *parent) { this->parent_ = parent; }
  void control(const std::string &value) override;
 protected:
  BonecoBleDevice *parent_{nullptr};
};

}  // namespace boneco_ble
}  // namespace esphome

#endif  // USE_ESP32
