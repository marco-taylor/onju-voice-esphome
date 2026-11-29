from pathlib import Path
import hashlib
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID
DEPENDENCIES=['onju_wakenet','onju_startup','voice_assistant','adf_pipeline']
ns=cg.esphome_ns.namespace('onju_native_selftest')
SelfTest=ns.class_('SelfTest',cg.Component)
CONFIG_SCHEMA=cv.Schema({cv.GenerateID():cv.declare_id(SelfTest)}).extend(cv.COMPONENT_SCHEMA)
async def to_code(config):
 data=(Path(__file__).parent/'alexa.wav').read_bytes()
 if hashlib.sha256(data).hexdigest()!='c3e11ccc3a479471a8248a208ef9f99a2ba0f185076d99f7fa4d25ce379e6033':raise cv.Invalid('Official sample checksum mismatch')
 cg.add_define('USE_ONJU_NATIVE_SELFTEST')
 cg.add_global(cg.RawStatement('alignas(16) static const uint8_t onju_test_wav[] = {'+','.join(str(x) for x in data)+'};'))
 var=cg.new_Pvariable(config[CONF_ID]);await cg.register_component(var,config)
 cg.add(var.set_data(cg.RawExpression('onju_wakenet_two_blob'),cg.RawExpression('onju_test_wav'),len(data)))
