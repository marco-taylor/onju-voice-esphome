import asyncio,json,tempfile
from pathlib import Path
from homeassistant.core import HomeAssistant
from homeassistant.config_entries import ConfigEntries
from homeassistant.setup import async_setup_component
from homeassistant import loader,bootstrap
from homeassistant.components import persistent_notification as pn
async def main():
 with tempfile.TemporaryDirectory(prefix='onju-restart-test-') as tmp:
  hass=HomeAssistant(tmp);loader.async_setup(hass)
  spec=json.loads(Path('/tmp/onju-restart-automation.json').read_text())
  ids=json.loads(Path('/tmp/onju-restart-ids.json').read_text())
  pending=ids['pending'];seen=ids['seen'];required=ids['required'];boot=ids['boot']
  calls=[]
  hass.bus.async_listen('call_service',lambda e:calls.append(e.data))
  config={'homeassistant':{'latitude':0,'longitude':0,'elevation':0,'time_zone':'UTC','unit_system':'metric'},'input_boolean':{pending.split('.')[1]:{'name':'Test pending'}},'input_text':{seen.split('.')[1]:{'name':'Test boot','max':16}},'persistent_notification':{},'automation':[spec]}
  assert await bootstrap.async_from_config_dict(config,hass) is hass
  await hass.async_start();await hass.async_block_till_done()
  async def update(entity,state):
   hass.states.async_set(entity,state);await hass.async_block_till_done()
  def is_pending():return hass.states.is_state(pending,'on')
  def note():return 'onju_voice_kueche_restart_required' in pn._async_get_or_create_notifications(hass)
  await update(required,'off');await update(boot,'a'*16)
  assert not is_pending() and not note() and hass.states.get(seen).state=='a'*16
  await update(required,'on');assert is_pending() and note()
  await update(required,'off');assert is_pending() and note(),'Reverting same boot must not clear latch'
  await update(required,'on');assert is_pending() and note()
  await update(boot,'unavailable');await update(required,'unavailable');assert is_pending() and note()
  await update(boot,'a'*16);await update(required,'off');assert is_pending() and note(),'Reconnect must not clear'
  await update('sensor.unrelated_boot','c'*16);assert is_pending() and note()
  hass.bus.async_fire('homeassistant_start');await hass.async_block_till_done();assert is_pending() and note(),'HA startup must not clear'
  await update(required,'unknown');await update(boot,'b'*16);assert is_pending() and note(),'No valid loaded confirmation'
  await update(required,'off');assert not is_pending() and not note() and hass.states.get(seen).state=='b'*16
  # Unknown baseline never proves a restart.
  await hass.services.async_call('input_text','set_value',{'entity_id':seen,'value':''},blocking=True)
  await update(required,'on');await update(required,'off');assert is_pending() and note()
  await update(boot,'c'*16);assert not is_pending() and not note()
  assert not any(c.get('domain') in ('button','esphome') or c.get('service') in ('restart','reboot') for c in calls)
  creates=[c for c in calls if c.get('domain')=='persistent_notification' and c.get('service')=='create'];assert creates and all(c['service_data']['notification_id']=='onju_voice_kueche_restart_required' for c in creates)
  await hass.async_stop()
  print(json.dumps({'PASS':True,'real_installed_HA_automation_engine':True,'initial_enrollment':True,'latch_multiple_changes':True,'revert_does_not_clear':True,'reconnect_does_not_clear':True,'unknown_unavailable_do_not_clear':True,'unrelated_device_ignored':True,'new_boot_plus_loaded_clears':True,'same_notification_id':True,'no_automatic_reboot':True}))
asyncio.run(main())
