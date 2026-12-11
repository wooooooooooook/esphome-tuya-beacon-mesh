import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC
from . import (
    CONF_TUYA_BEACON_MESH_ID,
    TuyaBeaconMeshHub,
    tuya_beacon_mesh_ns,
)

DEPENDENCIES = ["tuya_beacon_mesh"]

TuyaBeaconSeqSensor = tuya_beacon_mesh_ns.class_("TuyaBeaconSeqSensor", sensor.Sensor, cg.PollingComponent)

CONFIG_SCHEMA = (
    sensor.sensor_schema(
        TuyaBeaconSeqSensor,
        icon="mdi:counter",
        accuracy_decimals=0,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    )
    .extend(
        {
            cv.GenerateID(CONF_TUYA_BEACON_MESH_ID): cv.use_id(TuyaBeaconMeshHub),
        }
    )
    .extend(cv.polling_component_schema("60s"))
)


async def to_code(config):
    var = await sensor.new_sensor(config)
    await cg.register_component(var, config)

    hub = await cg.get_variable(config[CONF_TUYA_BEACON_MESH_ID])
    cg.add(var.set_hub(hub))
