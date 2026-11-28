import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import select
from esphome.const import CONF_ID

from esphome.components.boneco_ble import BonecoBleDevice, boneco_ble_ns

CONF_DEVICE_ID = "boneco_ble_id"
OPTIONS = ["manual", "auto", "baby", "sleep"]
BonecoBleSelect = boneco_ble_ns.class_("BonecoBleSelect", select.Select)

CONFIG_SCHEMA = select.select_schema(BonecoBleSelect).extend({
    cv.Required(CONF_DEVICE_ID): cv.use_id(BonecoBleDevice)
}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await select.register_select(var, config, options=OPTIONS)
    parent = await cg.get_variable(config[CONF_DEVICE_ID])
    cg.add(parent.register_mode_select(var))
