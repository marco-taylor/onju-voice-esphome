from pathlib import Path
p=Path('/config/onju-voice-assets/tetele-production/components/onju_wakenet')
assert not list(p.glob('peak_trace.*'))
for f in p.iterdir():
 if f.suffix in ('.cpp','.h','.py'):
  s=f.read_text();assert 'peak_trace' not in s and 'USE_ONJU_PEAK_TRACE' not in s and '--wrap=' not in s and 'CONFIG_HEAP_USE_HOOKS' not in s
s=(p/'onju_wakenet.cpp').read_text()
assert 'LAST_FAILURE' in s and '<24576' in s and '<131072' in s and '<4194304' in s
print('PASS no allocation trace/config/wrappers; lifecycle diagnostics and guards retained')
