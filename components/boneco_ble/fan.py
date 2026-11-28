import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import fan
from esphome.const import CONF_ID

from esphome.components.boneco_ble import BonecoBleDevice, boneco_ble_ns

CONF_BONECO_BLE_ID = "boneco_ble_id"
BonecoBleFanEntity = boneco_ble_ns.class_("BonecoBleFanEntity", fan.Fan)

CONFIG_SCHEMA = fan.fan_schema(BonecoBleFanEntity).extend(
    {cv.Required(CONF_BONECO_BLE_ID): cv.use_id(BonecoBleDevice)}
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await fan.register_fan(var, config)
    parent = await cg.get_variable(config[CONF_BONECO_BLE_ID])
    cg.add(parent.register_fan_entity(var))
