import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import CONF_ID

from esphome.components.boneco_ble import BonecoBleDevice, boneco_ble_ns

CONF_DEVICE_ID = "boneco_ble_id"
CONF_TYPE = "type"
BonecoBleHumiditySensor = boneco_ble_ns.class_("BonecoBleHumiditySensor", sensor.Sensor)
TYPE_VALUES = {"humidity": 0, "temperature": 1}


def _validate_config(config):
    kind = config[CONF_TYPE]
    metadata = {
        "unit_of_measurement": "°C" if kind == "temperature" else "%",
        "device_class": "temperature" if kind == "temperature" else "humidity",
        "state_class": "measurement",
        "accuracy_decimals": 0,
    }
    schema = sensor.sensor_schema(BonecoBleHumiditySensor, **metadata).extend({
        cv.Required(CONF_DEVICE_ID): cv.use_id(BonecoBleDevice),
        cv.Optional(CONF_TYPE, default="humidity"): cv.one_of(*TYPE_VALUES, lower=True),
    }).extend(cv.COMPONENT_SCHEMA)
    return schema(config)


CONFIG_SCHEMA = cv.All(
    cv.Schema({cv.Optional(CONF_TYPE, default="humidity"): cv.one_of(*TYPE_VALUES, lower=True)}, extra=cv.ALLOW_EXTRA),
    _validate_config,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await sensor.register_sensor(var, config)
    parent = await cg.get_variable(config[CONF_DEVICE_ID])
    if config[CONF_TYPE] == "temperature":
        cg.add(parent.register_temperature_sensor(var))
    else:
        cg.add(parent.register_humidity_sensor(var))
