"""Manual gain number: reject automatic-mode writes before application/persistence."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import number
from esphome.components.adf_pipeline.microphone import ADFMicrophone
from esphome.const import CONF_ID, ENTITY_CATEGORY_CONFIG

ns = cg.esphome_ns.namespace("onju_gain")
ManualGainNumber = ns.class_("ManualGainNumber", number.Number, cg.Component)
CONFIG_SCHEMA = number.number_schema(
    ManualGainNumber, icon="mdi:microphone-settings", entity_category=ENTITY_CATEGORY_CONFIG,
).extend({cv.Required("microphone_id"): cv.use_id(ADFMicrophone)}).extend(cv.COMPONENT_SCHEMA)

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await number.register_number(var, config, min_value=0, max_value=5, step=1)
    cg.add(var.set_microphone(await cg.get_variable(config["microphone_id"])))
