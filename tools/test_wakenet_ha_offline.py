from pathlib import Path
import runpy,subprocess
f=runpy.run_path(str(Path(__file__).with_name('test_wakenet_lifecycle.py')))
code=f['code'].split('int main(){',1)[0]+r'''
void stable(Rig&r){target_id=0;r.w.start();for(int i=0;i<40;i++)r.pump();assert(r.w.is_local_listening_healthy());}
void unchanged(Rig&r,int c,int d,unsigned gen){assert(creates==c&&destroys==d&&r.w.start_diag_.generation==gen&&r.w.ready_&&r.mic.is_running()&&r.w.is_local_listening_healthy());assert(r.w.flow_diag_.feed_live==1&&r.w.flow_diag_.fetch_live==1&&r.w.flow_diag_.mismatch==0);}
void detection_pending(Rig&r){target_id=1;std::vector<uint8_t>pcm(256,1);r.mic.cb(pcm);for(int i=0;i<1000&&!r.w.pending_detection_.load();i++)std::this_thread::sleep_for(std::chrono::milliseconds(1));target_id=0;assert(r.w.pending_detection_);}
int main(){
 stored.clear();
 // 1/2/3/7: actual worker, healthy disconnect/reconnect and both offline words.
 {Rig r;stable(r);const int c=creates,d=destroys;const auto gen=r.w.start_diag_.generation.load();
  r.w.set_ha_available(false);assert(!r.w.is_ha_available());unchanged(r,c,d,gen);
  for(int id:{1,2}){target_id=id;for(int i=0;i<20;i++)r.pump();assert(r.w.offline_detections_>0&&r.w.detected_trigger_.calls==0);unchanged(r,c,d,gen);}
  target_id=0;r.w.set_ha_available(true);assert(r.w.is_ha_available());for(int i=0;i<20;i++)r.pump();unchanged(r,c,d,gen);
  for(int i=0;i<100;i++){r.w.set_ha_available(false);r.w.set_ha_available(false);r.w.set_ha_available(true);r.w.set_ha_available(true);r.pump();}unchanged(r,c,d,gen);
 }
 // 5A/B: detection exists, disconnect occurs BEFORE mainloop handover admission.
 {Rig r;stable(r);int c=creates,d=destroys;auto gen=r.w.start_diag_.generation.load();detection_pending(r);r.w.set_ha_available(false);r.w.loop();for(int i=0;i<20;i++)r.pump();unchanged(r,c,d,gen);assert(r.w.detected_trigger_.calls==0&&!r.w.is_handover_current());}
 // 5C/D: fast reconnect must not admit a detection from the old VA subscription.
 {Rig r;stable(r);int c=creates,d=destroys;auto gen=r.w.start_diag_.generation.load();detection_pending(r);r.w.set_ha_available(false);r.w.set_ha_available(true);r.w.loop();for(int i=0;i<20;i++)r.pump();unchanged(r,c,d,gen);assert(r.w.detected_trigger_.calls==0);}
 // 4: online path still destroys/releases microphone before delivering the same phrase.
 {Rig r;stable(r);int d=destroys;target_id=2;r.finish();assert(destroys==d+1&&r.mic.stops==1&&r.w.detected_trigger_.calls==1&&r.w.detected_trigger_.last==WakeNet::PHRASES[1]);}
 // After explicit admission this is ACTIVE_HANDOVER; old safe teardown remains.
 // Disconnect invalidates the final callback, even if HA re-subscribes before cleanup completes.
 {Rig r;stable(r);detection_pending(r);r.w.loop();assert(r.w.stop_requested_&&(r.w.ha_session_.load()&2U));r.w.set_ha_available(false);r.w.set_ha_available(true);r.finish();assert(r.w.detected_trigger_.calls==0&&!r.w.is_handover_current()&&!r.w.is_running());}
 // 6/E: active VA can_listen guard and already stopping paths are not overridden by subscription events.
 {Rig r;stable(r);r.allowed=false;r.w.set_ha_available(false);assert(!r.w.is_local_listening_healthy());r.w.loop();r.finish();assert(!r.w.is_running()&&!r.mic.is_running());r.w.set_ha_available(true);assert(!r.w.is_local_listening_healthy());}
 // Default must fail closed before any VA subscription, including fresh boot.
 {WakeNet w;assert(!w.is_ha_available()&&!w.is_handover_current());}
}
'''
out=f['out'];(out/'ha_offline_test.cpp').write_text(code)
subprocess.run(['g++','-std=c++17','-pthread','-fsanitize=address,undefined','-g','-I'+str(f['inc']),'-I'+f['src'],str(out/'ha_offline_test.cpp'),'-o',str(out/'ha_offline_test')],check=True)
r=subprocess.run([str(out/'ha_offline_test')],capture_output=True,text=True,timeout=30)
assert r.returncode==0,r.stdout+r.stderr
# Actual YAML wiring, not a replacement product implementation.
y=(f['ROOT']/'onju-voice.yaml').read_text()
assert 'id(wakenet).set_ha_available(true)' in y and 'id(wakenet).set_ha_available(false)' in y
assert y.count('healthy local listening retained')==2 and 'id(wakenet).is_handover_current()' in y
print('PASS: healthy offline/reconnect, both offline words, pending detection races, session turnover, online release ordering, active VA/teardown; real component with mocked vendor DSP, ASAN/UBSAN.')
