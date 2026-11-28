import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import button, time
from esphome.const import CONF_ID, ENTITY_CATEGORY_CONFIG

from esphome.components.boneco_ble import BonecoBleDevice, boneco_ble_ns

CONF_DEVICE_ID = "boneco_ble_id"
CONF_TYPE = "type"
CONF_TIME_ID = "time_id"
TYPE_VALUES = {"cleaning": 0, "iss_replacement": 1}
BonecoBleButton = boneco_ble_ns.class_("BonecoBleButton", button.Button)

CONFIG_SCHEMA = button.button_schema(BonecoBleButton, entity_category=ENTITY_CATEGORY_CONFIG).extend({
    cv.Required(CONF_DEVICE_ID): cv.use_id(BonecoBleDevice),
    cv.Required(CONF_TYPE): cv.one_of(*TYPE_VALUES, lower=True),
    cv.Required(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await button.register_button(var, config)
    parent = await cg.get_variable(config[CONF_DEVICE_ID])
    clock = await cg.get_variable(config[CONF_TIME_ID])
    cg.add(parent.register_button(var, TYPE_VALUES[config[CONF_TYPE]], clock))
