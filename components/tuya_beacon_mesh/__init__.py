import esphome.codegen as cg
from esphome.components import esp32_ble_tracker
import esphome.config_validation as cv
from esphome.const import CONF_ID
from esphome.core import CORE

CODEOWNERS = ["@wooooooooooook"]
DEPENDENCIES = ["esp32_ble"]
AUTO_LOAD = []
MULTI_CONF = False

CONF_TUYA_BEACON_MESH_ID = "tuya_beacon_mesh_id"
CONF_BEACON_KEY = "beacon_key"
CONF_LOCAL_KEY = "local_key"
CONF_NODE_ID = "node_id"
CONF_SOURCE_ADDRESS = "source_address"
CONF_INITIAL_SEQUENCE = "initial_sequence"
CONF_BLE_TRACKER_ID = "ble_tracker_id"
CONF_TX_POWER = "tx_power"
CONF_FRAME_HOLD_MS = "frame_hold_ms"
CONF_DEBOUNCE_MS = "debounce_ms"
CONF_ADV_INTERVAL_MS = "adv_interval_ms"
CONF_FLAGS_BYTE = "flags_byte"

tuya_beacon_mesh_ns = cg.esphome_ns.namespace("tuya_beacon_mesh")
TuyaBeaconMeshHub = tuya_beacon_mesh_ns.class_("TuyaBeaconMeshHub", cg.Component)


def _wrap_sensitive(validator):
    return cv.sensitive(validator) if hasattr(cv, "sensitive") else validator


def _require_esp_idf(config):
    if getattr(CORE, "using_arduino", False):
        raise cv.Invalid(
            "tuya_beacon_mesh requires the ESP-IDF framework "
            "(set 'esp32: framework: type: esp-idf')"
        )
    return config


def _validate_hex_key_32(value):
    value = cv.string_strict(value).strip()
    if len(value) != 32:
        raise cv.Invalid("beacon_key must be a 32-character hex string (16 bytes)")
    try:
        bytes.fromhex(value)
    except ValueError as err:
        raise cv.Invalid(f"beacon_key must be valid hex: {err}") from err
    return value


def _validate_local_key(value):
    value = cv.string_strict(value)
    if len(value) == 16:
        return value
    if len(value) == 32:
        try:
            bytes.fromhex(value)
            return value
        except ValueError as err:
            raise cv.Invalid(f"32-char local_key must be valid hex: {err}") from err
    raise cv.Invalid("local_key must be 16 ASCII characters or 32 hex characters")


validate_hex_key_32 = _wrap_sensitive(_validate_hex_key_32)
validate_local_key = _wrap_sensitive(_validate_local_key)


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(TuyaBeaconMeshHub),
            cv.Required(CONF_BEACON_KEY): validate_hex_key_32,
            cv.Optional(CONF_BLE_TRACKER_ID): cv.use_id(esp32_ble_tracker.ESP32BLETracker),
            cv.Optional(CONF_SOURCE_ADDRESS, default=0x8001): cv.hex_uint16_t,
            cv.Optional(CONF_INITIAL_SEQUENCE, default=0x0100): cv.hex_uint16_t,
            cv.Optional(CONF_TX_POWER, default=20): cv.int_range(min=-12, max=20),
            cv.Optional(CONF_FRAME_HOLD_MS, default=800): cv.int_range(min=200, max=5000),
            cv.Optional(CONF_DEBOUNCE_MS, default=150): cv.int_range(min=0, max=2000),
            cv.Optional(CONF_ADV_INTERVAL_MS, default=25): cv.int_range(min=20, max=200),
            cv.Optional(CONF_FLAGS_BYTE, default=0x01): cv.hex_uint8_t,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp32,
    _require_esp_idf,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    cg.add(var.set_beacon_key(config[CONF_BEACON_KEY]))
    cg.add(var.set_source_address(config[CONF_SOURCE_ADDRESS]))
    cg.add(var.set_initial_sequence(config[CONF_INITIAL_SEQUENCE]))
    cg.add(var.set_tx_power(config[CONF_TX_POWER]))
    cg.add(var.set_frame_hold_ms(config[CONF_FRAME_HOLD_MS]))
    cg.add(var.set_debounce_ms(config[CONF_DEBOUNCE_MS]))
    cg.add(var.set_adv_interval_ms(config[CONF_ADV_INTERVAL_MS]))
    cg.add(var.set_flags_byte(config[CONF_FLAGS_BYTE]))

    if CONF_BLE_TRACKER_ID in config:
        tracker = await cg.get_variable(config[CONF_BLE_TRACKER_ID])
        cg.add(var.set_ble_tracker(tracker))
        cg.add_define("USE_TUYA_BEACON_BLE_TRACKER")
        # Reserve a parsed-advertisement listener slot on the shared tracker so
        # the hub can receive P2 state reports. Newer ESPHome versions size the
        # tracker's listener list at codegen time and otherwise compile
        # register_listener() out entirely.
        if hasattr(esp32_ble_tracker, "register_ble_features") and hasattr(esp32_ble_tracker, "BLEFeatures"):
            esp32_ble_tracker.register_ble_features({esp32_ble_tracker.BLEFeatures.ESP_BT_DEVICE})
        if hasattr(cg, "slot_counter"):
            cg.slot_counter("ESPHOME_ESP32_BLE_TRACKER_LISTENER_COUNT")()
