from pathlib import Path
import re,subprocess,tempfile
source=Path('/config/onju-voice-assets/tetele-production/components/onju_wakenet/onju_wakenet.cpp').read_text()
expr=re.search(r'if\((heap_caps_get_free_size.*)\)\{self->diag\("AFE_ERR_MEMORY_PRE"',source)[1]
assert '<131072' in expr and '<24576' in expr and '<4194304' in expr
assert '<98304' in source and '<24576' in source and '<2097152' in source
post=re.search(r'if\((heap_caps_get_free_size.*)\)\{self->diag\("AFE_ERR_MEMORY_POST"',source)[1]
assert '<98304' in post and '<24576' in post and '<2097152' in post
code='''#include <cassert>
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_SPIRAM 4
static unsigned total,largest,psram;
unsigned heap_caps_get_free_size(unsigned c){return c==4?psram:total;}
unsigned heap_caps_get_largest_free_block(unsigned){return largest;}
bool abort_pre(){return EXPR;}
bool abort_post(){return POST;}
int main(){total=162636;largest=49152;psram=8331068;assert(!abort_pre());
largest=23552;assert(abort_pre());largest=24575;assert(abort_pre());
largest=24576;assert(!abort_pre());largest=31744;assert(!abort_pre());largest=32768;assert(!abort_pre());
largest=49152;total=131071;assert(abort_pre());total=131072;psram=4194303;assert(abort_pre());
psram=4194304;assert(!abort_pre());
total=98304;psram=2097152;largest=31744;assert(!abort_post());
largest=24576;assert(!abort_post());largest=24575;assert(abort_post());
largest=31744;total=98303;assert(abort_post());total=98304;psram=2097151;assert(abort_post());}
'''.replace('EXPR',expr).replace('POST',post)
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.cpp').write_text(code)
 subprocess.run(['g++','-std=c++17',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
print('PASS actual PRE: 23552/24575 FAIL; 24576/31744/32768 PASS; total/PSRAM and POST boundaries preserved')
