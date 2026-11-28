import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import ble_client
from esphome.components.ble_client import CONF_BLE_CLIENT_ID
from esphome.const import CONF_ID, PLATFORM_ESP32

CODEOWNERS = ["@adamscybot"]
DEPENDENCIES = ["ble_client", "esp32"]
AUTO_LOAD = ["ble_client", "number", "switch", "sensor", "binary_sensor", "select", "text_sensor", "button", "fan"]

CONF_BLE_CLIENT = "ble_client_id"
CONF_DEVICE_KEY = "device_key"
CONF_DEVICE_MODEL = "device_model"
CONF_OPTIMISTIC = "optimistic"

boneco_ble_ns = cg.esphome_ns.namespace("boneco_ble")
BonecoBleDevice = boneco_ble_ns.class_("BonecoBleDevice", cg.Component, ble_client.BLEClientNode)


def _validate_device_key(value):
    value = cv.string_strict(value).lower()
    if len(value) != 32:
        raise cv.Invalid("device_key must be 32 hex characters")
    if any(c not in "0123456789abcdef" for c in value):
        raise cv.Invalid("device_key must be hex characters only")
    return value


DEVICE_SCHEMA = cv.Schema({
    cv.GenerateID(): cv.declare_id(BonecoBleDevice),
    cv.Required(CONF_BLE_CLIENT): cv.use_id(ble_client.BLEClient),
    cv.Required(CONF_DEVICE_KEY): _validate_device_key,
    cv.Optional(CONF_DEVICE_MODEL, default="generic"): cv.one_of("generic", "w400", lower=True),
    cv.Optional(CONF_OPTIMISTIC, default=False): cv.boolean,
}).extend(cv.COMPONENT_SCHEMA)

CONFIG_SCHEMA = cv.All(cv.ensure_list(DEVICE_SCHEMA), cv.only_on([PLATFORM_ESP32]))


async def to_code(config):
    for conf in config:
        var = cg.new_Pvariable(conf[CONF_ID])
        await cg.register_component(var, conf)
        await ble_client.register_ble_node(var, {CONF_BLE_CLIENT_ID: conf[CONF_BLE_CLIENT]})
        cg.add(var.set_optimistic(conf[CONF_OPTIMISTIC]))
        cg.add(var.set_device_key(conf[CONF_DEVICE_KEY]))
        cg.add(var.set_device_model(conf[CONF_DEVICE_MODEL]))
    cg.add_build_flag('-DMBEDTLS_CONFIG_FILE=\\"mbedtls/esp_config.h\\"')
