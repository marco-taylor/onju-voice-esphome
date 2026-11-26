"""Acknowledged NS control; persistence belongs to the AFE consumer, not an optimistic switch."""
from esphome import codegen as cg, config_validation as cv
from esphome.components import switch
from esphome.const import CONF_ID, ENTITY_CATEGORY_CONFIG
from . import ns, WakeNet

DEPENDENCIES = ["onju_wakenet"]
NoiseSuppressionSwitch = ns.class_("NoiseSuppressionSwitch", switch.Switch)
VoiceActivityDetectionSwitch = ns.class_("VoiceActivityDetectionSwitch", switch.Switch)
BASE_SCHEMA = switch.switch_schema(
    NoiseSuppressionSwitch, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:waveform",
    default_restore_mode="DISABLED",  # Parent owns the sole NVS key and native acknowledgement.
).extend({cv.Required("onju_wakenet_id"): cv.use_id(WakeNet)})

CONFIG_SCHEMA = cv.typed_schema({
    "noise_suppression": BASE_SCHEMA,
    "voice_activity_detection": switch.switch_schema(VoiceActivityDetectionSwitch, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:account-voice", default_restore_mode="DISABLED").extend({cv.Required("onju_wakenet_id"): cv.use_id(WakeNet)}),
}, key="type", default_type="noise_suppression")

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await switch.register_switch(var, config)
    cg.add(var.set_parent(await cg.get_variable(config["onju_wakenet_id"])))
