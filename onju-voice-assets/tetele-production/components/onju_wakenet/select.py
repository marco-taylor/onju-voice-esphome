"""Boot-latched WakeNet10 detection mode; never changes an active AFE."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import select
from esphome.const import CONF_ID, ENTITY_CATEGORY_CONFIG
from . import ns, WakeNet
DetectionModeSelect=ns.class_("DetectionModeSelect",select.Select,cg.Component)
CONFIG_SCHEMA=select.select_schema(DetectionModeSelect,icon="mdi:ear-hearing",entity_category=ENTITY_CATEGORY_CONFIG).extend({cv.Required("wakenet_id"):cv.use_id(WakeNet)}).extend(cv.COMPONENT_SCHEMA)
async def to_code(config):
 var=cg.new_Pvariable(config[CONF_ID])
 await cg.register_component(var,config)
 await select.register_select(var,config,options=["Normal","Aggressiv"])
 cg.add(var.set_parent(await cg.get_variable(config["wakenet_id"])))
