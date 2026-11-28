import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import number
from esphome.const import CONF_ID

from esphome.components.boneco_ble import BonecoBleDevice, boneco_ble_ns

CONF_DEVICE_ID = "boneco_ble_id"
CONF_TYPE = "type"
TYPE_VALUES = {"min_led_brightness": 0, "max_led_brightness": 1, "fan_speed": 2, "target_humidity": 3}
BonecoBleNumber = boneco_ble_ns.class_("BonecoBleNumber", number.Number)

CONFIG_SCHEMA = number.number_schema(BonecoBleNumber).extend({
    cv.Required(CONF_DEVICE_ID): cv.use_id(BonecoBleDevice),
    cv.Required(CONF_TYPE): cv.one_of(*TYPE_VALUES, lower=True),
}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    kind = config[CONF_TYPE]
    if kind == "fan_speed":
        minimum, maximum = 1, 6
    elif kind == "target_humidity":
        minimum, maximum = 30, 70
    else:
        minimum, maximum = 0, 100
    await number.register_number(var, config, min_value=minimum, max_value=maximum, step=1)
    parent = await cg.get_variable(config[CONF_DEVICE_ID])
    cg.add(parent.register_number(var, TYPE_VALUES[kind]))
