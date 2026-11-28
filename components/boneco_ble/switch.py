import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import switch
from esphome.const import CONF_ID

from esphome.components.boneco_ble import BonecoBleDevice, boneco_ble_ns

CONF_DEVICE_ID = "boneco_ble_id"
CONF_TYPE = "type"
TYPE_VALUES = {"power": 0, "child_lock": 1}
BonecoBleSwitch = boneco_ble_ns.class_("BonecoBleSwitch", switch.Switch)

CONFIG_SCHEMA = switch.switch_schema(BonecoBleSwitch).extend({
    cv.Required(CONF_DEVICE_ID): cv.use_id(BonecoBleDevice),
    cv.Optional(CONF_TYPE, default="power"): cv.one_of(*TYPE_VALUES, lower=True),
}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await switch.register_switch(var, config)
    parent = await cg.get_variable(config[CONF_DEVICE_ID])
    cg.add(parent.register_switch(var, TYPE_VALUES[config[CONF_TYPE]]))
