import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from . import (
    CONF_LOCAL_KEY,
    CONF_NODE_ID,
    CONF_TUYA_BEACON_MESH_ID,
    TuyaBeaconMeshHub,
    tuya_beacon_mesh_ns,
    validate_local_key,
)

DEPENDENCIES = ["tuya_beacon_mesh"]

TuyaBeaconPingButton = tuya_beacon_mesh_ns.class_("TuyaBeaconPingButton", button.Button, cg.Component)

CONFIG_SCHEMA = button.button_schema(
    TuyaBeaconPingButton,
    icon="mdi:radar",
).extend(
    {
        cv.GenerateID(CONF_TUYA_BEACON_MESH_ID): cv.use_id(TuyaBeaconMeshHub),
        cv.Required(CONF_NODE_ID): cv.hex_uint16_t,
        cv.Required(CONF_LOCAL_KEY): validate_local_key,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = await button.new_button(config)
    await cg.register_component(var, config)

    hub = await cg.get_variable(config[CONF_TUYA_BEACON_MESH_ID])
    cg.add(var.set_hub(hub))
    cg.add(var.set_node_id(config[CONF_NODE_ID]))
    cg.add(var.set_local_key(config[CONF_LOCAL_KEY]))
