import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import text_sensor
from esphome.const import CONF_ID, ENTITY_CATEGORY_DIAGNOSTIC

from esphome.components.boneco_ble import BonecoBleDevice, boneco_ble_ns

CONF_DEVICE_ID = "boneco_ble_id"
CONF_TYPE = "type"
TYPE_VALUES = {
    "mac_address": 0, "serial_number": 1, "software_version": 2, "hardware_version": 3,
    "next_cleaning": 4, "next_iss_replacement": 5, "ble_connected": 6, "device_info_available": 7,
}
BonecoBleTextSensor = boneco_ble_ns.class_("BonecoBleTextSensor", text_sensor.TextSensor)


def _validate_config(config):
    kind = config[CONF_TYPE]
    kwargs = {"device_class": "date"} if kind in ("next_cleaning", "next_iss_replacement") else {"entity_category": ENTITY_CATEGORY_DIAGNOSTIC}
    schema = text_sensor.text_sensor_schema(BonecoBleTextSensor, **kwargs).extend({
        cv.Required(CONF_DEVICE_ID): cv.use_id(BonecoBleDevice),
        cv.Required(CONF_TYPE): cv.one_of(*TYPE_VALUES, lower=True),
    }).extend(cv.COMPONENT_SCHEMA)
    return schema(config)


CONFIG_SCHEMA = cv.All(
    cv.Schema({cv.Required(CONF_TYPE): cv.one_of(*TYPE_VALUES, lower=True)}, extra=cv.ALLOW_EXTRA),
    _validate_config,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await text_sensor.register_text_sensor(var, config)
    parent = await cg.get_variable(config[CONF_DEVICE_ID])
    cg.add(parent.register_text_sensor(var, TYPE_VALUES[config[CONF_TYPE]]))
