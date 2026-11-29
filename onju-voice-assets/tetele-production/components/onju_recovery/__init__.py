"""Single-owner, boot-local VA recovery; no worker or audio processing."""
from esphome import automation
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import onju_wakenet, voice_assistant
from esphome.components.adf_pipeline.microphone import ADFMicrophone
from esphome.const import CONF_ID
DEPENDENCIES=["onju_wakenet","voice_assistant","adf_pipeline"]
ns=cg.esphome_ns.namespace("onju_recovery")
Recovery=ns.class_("Recovery",cg.Component)
CONFIG_SCHEMA=cv.Schema({cv.GenerateID():cv.declare_id(Recovery),cv.Optional("on_recovered"):automation.validate_automation(single=True),cv.Required("wakenet"):cv.use_id(onju_wakenet.WakeNet),cv.Required("microphone"):cv.use_id(ADFMicrophone),cv.Required("voice_assistant"):cv.use_id(voice_assistant.VoiceAssistant),**{cv.Required(k):cv.returning_lambda for k in ["allowed","media_idle","handover_idle"]}}).extend(cv.COMPONENT_SCHEMA)
async def to_code(config):
 var=cg.new_Pvariable(config[CONF_ID]);await cg.register_component(var,config)
 for k in ["wakenet","microphone","voice_assistant"]:cg.add(getattr(var,"set_"+k)(await cg.get_variable(config[k])))
 for k in ["allowed","media_idle","handover_idle"]:cg.add(getattr(var,"set_"+k)(await cg.process_lambda(config[k],[],return_type=cg.bool_)))

 if "on_recovered" in config:await automation.build_automation(var.get_success_trigger(),[],config["on_recovered"])
