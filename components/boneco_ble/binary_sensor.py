import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.const import CONF_ID

from esphome.components.boneco_ble import BonecoBleDevice, boneco_ble_ns

CONF_DEVICE_ID = "boneco_ble_id"
CONF_TYPE = "type"
TYPE_VALUES = {"no_water": 0, "hum_pack_error": 1, "ble_connected": 2, "device_info_available": 3}
BonecoBleBinarySensor = boneco_ble_ns.class_("BonecoBleBinarySensor", binary_sensor.BinarySensor)

CONFIG_SCHEMA = binary_sensor.binary_sensor_schema(BonecoBleBinarySensor).extend({
    cv.Required(CONF_DEVICE_ID): cv.use_id(BonecoBleDevice),
    cv.Required(CONF_TYPE): cv.one_of(*TYPE_VALUES, lower=True),
}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await binary_sensor.register_binary_sensor(var, config)
    parent = await cg.get_variable(config[CONF_DEVICE_ID])
    cg.add(parent.register_binary_sensor(var, TYPE_VALUES[config[CONF_TYPE]]))
