# esphome-boneco-ble

> [!WARNING]
> This is WIP/alpha software and is not feature complete. As such, there are no tagged releases yet. The API is subject to change.

This is an external component for [ESPHome](https://esphome.io/) that allows integration of Boneco BLE devices (**currently just fans**) with Home Assistant.

In my opinion, these are amongst the highest quality, nicely designed & aesthetically pleasing fans for the home on the market. They already support local interaction via Bluetooth.

But now...I invite you to go to the next level with this gratuitous ESPHome integration! Want to be bathed in a cooling breeze when the temperature crosses your threshold? Left the house and forgot to turn your fan off? Or will you simply never rest until you can enjoy the strange nerdy-satisfaction of Home Assistant totality? Well, now you can!

## ESPHome Component vs HA Integration

> [!NOTE]
> I wrote most of the code a long time back and put it on the backburner half done. I am now revisiting. Since then https://github.com/DeKaN/ha-boneco came into existence and has gone on to solve device support, binding without sniffing the key, etc. I will begin to bring this project up to speed.

This project is a native ESPHome component and so does not utilise "BLE proxies". This approach is a different niche that may or may not be good for you:

* BLE connections terminate at the ESP32, which handles everything on device.
  * Does not add to contention problems with other Home Assistant integrations, and is not affected by them in the other direction.
  * The scalability model is different (predictable and controlled, but more rigid and configured by yourself).
  * State updates are almost instant and stability is consistent.
* Support for niche use cases, e.g:
  * Direct interaction with other hardware components.
  * High level of advanced configuration/integration opportunities via ESPHome YAML.
  * Novel solutions such as using Zigbee instead of Wi-Fi as backhaul.
  * Doesn't need Home Assistant at all if you don't want. Works when it's down.

## Features

### Device support

The project currently only supports fans in the Boneco BLE range.

#### Fans

Models supported:

* ✅ F235 (fully tested)
* ✅ F225 (likely, unconfirmed)
* ⚠️ W400 (control and telemetry entities; validate on hardware)

Capabilities:

* ✅ Bidirectional on/off control.
* ✅ Bidirectional variable speed control.
* ❌ The built-in timer cannot be configured yet. However, you can automate via ESPHome/Home Assistant.

## Prerequisites

The following are required:

* A supported device as above.
* An ESP32 controller.

In order to capture your own device key, you will also require the following (once per device only):

* A mobile device with the Boneco app installed.
* Physical access to your fan in order to execute a pairing process to your mobile device.
* A BLE sniffer dongle such as the [nRF52840](https://www.nordicsemi.com/Products/Development-hardware/nRF52840-Dongle) and a Windows/Mac/Linux machine.

## Preparation

You must first retrieve your device MAC address and device key by sniffing it over the air. As outlined above, a BLE sniffer device is needed to complete this.

This process is somewhat involved at the moment so head over to [Capturing device details](./docs/capturing-device-details/README.md) and come back here when you have obtained the necessary details.

## Configuration

The examples use one reusable W400 template, one device-specific YAML file, and a partition table:

| File | Purpose |
| --- | --- |
| [`_template-boneco-w400.yaml`](./examples/_template-boneco-w400.yaml) | Complete W400 template: ESPHome node defaults, Wi-Fi, BLE client, Boneco component, and all Boneco entities. |
| [`boneco-w400-bedroom.yaml`](./examples/boneco-w400-bedroom.yaml) | Configuration for a particular W400 device; overrides the key, MAC address, and model, and adds ESP32-C6/Zigbee settings. |
| [`partitions.csv`](./examples/partitions.csv) | ESP32-C6 partition table with two OTA application slots. |

Keep all three files in the same ESPHome configuration directory, or adjust the `!include` path and partition-table path accordingly.

### W400 template

The `_template-boneco-w400.yaml` file is self-contained: it includes the Wi-Fi and logging settings, external component source, SNTP, BLE client, `boneco_ble` device entry, and all Boneco entities exposed to Home Assistant:

The external component source in the template uses this branch reference:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/timonych/esphome-boneco-ble
      ref: feature@boneco-w400
    components: [boneco_ble]
```

* Internal fan entity, power switch, child lock, and operating mode.
* Fan speed, target humidity, and minimum/maximum LED brightness controls.
* Temperature and humidity sensors.
* Water and humidifier-pack status.
* BLE connection, RSSI, and device information sensors.
* Cleaning and ISS replacement maintenance buttons.

It defines default substitutions for the node name, device key, MAC address, and device model. Override these in the device-specific configuration. The device key must contain 32 hexadecimal characters.

### Device-specific configuration

The device configuration imports the complete W400 template and overrides the values that identify the physical device:

```yaml
packages:
  remote_config: !include _template-boneco-w400.yaml

substitutions:
  devicename: boneco-w400-ble-bedroom
  esphome_name: ${devicename}
  esphome_friendly_name: ${esphome_name}
  boneco_ble_device_key: !secret boneco_w400_bedroom_key
  boneco_ble_mac_address: !secret boneco_w400_bedroom_mac
  boneco_ble_device_model: "w400"
```

The device-specific example also configures the ESP32-C6, uses `partitions.csv`, disables Zigbee routing, and adds the boot-button factory-reset action and chip-temperature diagnostic sensor. See the [complete device example](./examples/boneco-w400-bedroom.yaml).

Add the device credentials to ESPHome's `secrets.yaml`:

```yaml
boneco_w400_bedroom_key: "YOUR_32_CHARACTER_HEX_DEVICE_KEY"
boneco_w400_bedroom_mac: "AA:BB:CC:DD:EE:FF"
```

Do not commit real device keys or private MAC addresses to a public repository.

### Partition table

The supplied `partitions.csv` defines NVS, OTA metadata, and two application slots (`ota_0` and `ota_1`). The device configuration refers to it with:

```yaml
esp32:
  variant: esp32c6
  partitions: partitions.csv
  cpu_frequency: 160MHz
  framework:
    type: esp-idf
```

### Multiple devices

Use one device-specific YAML file per physical Boneco device. Each file can import the same W400 template while overriding `devicename`, `boneco_ble_device_key`, `boneco_ble_mac_address`, and `boneco_ble_device_model`. Give each ESPHome node a unique name and supply the matching key and MAC address.

The template declares one `ble_client` and one `boneco_ble` device entry. For multiple Boneco devices on the same ESP32, add another entry under `boneco_ble` and reference its ID from the corresponding entities using `boneco_ble_id`.

## FAQ

### Can I continue to use the mobile app alongside this project?

Currently, not in a practical way. The device seems to only allow for one exclusive client. This component occupies this slot since it needs to hold a long-term connection such that it can receive updates from the device about its state. This is initiated as soon as the ESPHome boots.

Mobile app clients will not be able to connect. Note that if a mobile device is actively talking to the device before ESPHome tries to connect, then ESPHome may be blocked.

Home Assistant becomes the centralised shared location to manage the device.

It may be theoretically possible to retain app control with some sort of Bluetooth host on the ESP32, but I have not explored this yet. However, this seems lower priority since you can just use Home Assistant.

If you wish to use the app, switch off your ESPHome device.

## Disclaimer

This external component is provided “as is” and maintained by the community. It is not affiliated with nor supported by Boneco.

Contributors and maintainers are not responsible for any damage, downtime, warranty issues, or other consequences arising from its use. If you choose to use or modify this project, you do so at your own risk.
