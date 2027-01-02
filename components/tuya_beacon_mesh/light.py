import esphome.codegen as cg
from esphome.components import light
import esphome.config_validation as cv
from esphome.const import (
    CONF_COLD_WHITE_COLOR_TEMPERATURE,
    CONF_OUTPUT_ID,
    CONF_WARM_WHITE_COLOR_TEMPERATURE,
)
from . import (
    CONF_LOCAL_KEY,
    CONF_NODE_ID,
    CONF_TUYA_BEACON_MESH_ID,
    TuyaBeaconMeshHub,
    tuya_beacon_mesh_ns,
    validate_local_key,
)

DEPENDENCIES = ["tuya_beacon_mesh"]

CONF_POWER_DP = "power_dp"
CONF_COLOR_FORMAT = "color_format"
CONF_WHITE_AS_COLOR = "white_as_color"
CONF_REQUEST_ACK = "request_ack"

TuyaBeaconLight = tuya_beacon_mesh_ns.class_("TuyaBeaconLight", cg.Component, light.LightOutput)

CONFIG_SCHEMA = cv.All(
    light.RGB_LIGHT_SCHEMA.extend(
        {
            cv.GenerateID(CONF_OUTPUT_ID): cv.declare_id(TuyaBeaconLight),
            cv.GenerateID(CONF_TUYA_BEACON_MESH_ID): cv.use_id(TuyaBeaconMeshHub),
            cv.Required(CONF_NODE_ID): cv.hex_uint16_t,
            cv.Required(CONF_LOCAL_KEY): validate_local_key,
            cv.Optional(CONF_COLD_WHITE_COLOR_TEMPERATURE, default="6500 K"): cv.color_temperature,
            cv.Optional(CONF_WARM_WHITE_COLOR_TEMPERATURE, default="2700 K"): cv.color_temperature,
            cv.Optional(CONF_POWER_DP, default=1): cv.int_range(min=1, max=255),
            cv.Optional(CONF_COLOR_FORMAT, default="4byte"): cv.one_of("4byte", "6byte_hsv", lower=True),
            cv.Optional(CONF_WHITE_AS_COLOR, default=False): cv.boolean,
            cv.Optional(CONF_REQUEST_ACK, default=False): cv.boolean,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    light.validate_color_temperature_channels,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_OUTPUT_ID])
    await cg.register_component(var, config)
    await light.register_light(var, config)

    hub = await cg.get_variable(config[CONF_TUYA_BEACON_MESH_ID])
    cg.add(var.set_hub(hub))
    cg.add(var.set_node_id(config[CONF_NODE_ID]))
    cg.add(var.set_local_key(config[CONF_LOCAL_KEY]))
    cg.add(var.set_cold_white_mireds(config[CONF_COLD_WHITE_COLOR_TEMPERATURE]))
    cg.add(var.set_warm_white_mireds(config[CONF_WARM_WHITE_COLOR_TEMPERATURE]))
    cg.add(var.set_power_dp(config[CONF_POWER_DP]))
    cg.add(var.set_color_format(config[CONF_COLOR_FORMAT]))
    cg.add(var.set_white_as_color(config[CONF_WHITE_AS_COLOR]))
    cg.add(var.set_request_ack(config[CONF_REQUEST_ACK]))
