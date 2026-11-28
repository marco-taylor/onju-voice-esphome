"""Relative WakeNet10 threshold, serialized by the existing Fetch worker."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import number
from esphome.const import CONF_ID, ENTITY_CATEGORY_CONFIG
from . import ns, WakeNet
SensitivityNumber=ns.class_("SensitivityNumber",number.Number,cg.Component)
CONFIG_SCHEMA=number.number_schema(SensitivityNumber,icon="mdi:ear-hearing",entity_category=ENTITY_CATEGORY_CONFIG).extend({cv.Required("wakenet_id"):cv.use_id(WakeNet)}).extend(cv.COMPONENT_SCHEMA)
async def to_code(config):
 var=cg.new_Pvariable(config[CONF_ID])
 await cg.register_component(var,config)
 await number.register_number(var,config,min_value=0,max_value=100,step=1)
 cg.add(var.set_parent(await cg.get_variable(config["wakenet_id"])))
