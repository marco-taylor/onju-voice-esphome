"""Independent rational binary32 oracle + actual diagnostic C++ guard, no native model emulation."""
from pathlib import Path
from fractions import Fraction
import struct,subprocess,tempfile,json
r=Path(__file__).resolve().parents[1];d=r/'onju-voice-assets/tetele-production/components/onju_native_selftest'
def binary32(value):
 value=Fraction(value)
 if value==0:return 0
 sign=0
 if value<0:sign=1<<31;value=-value
 e=0
 while value<Fraction(2)**e:e-=1
 while value>=Fraction(2)**(e+1):e+=1
 scaled=value/Fraction(2)**(e-23);q,rem=divmod(scaled.numerator,scaled.denominator)
 if rem*2>scaled.denominator or (rem*2==scaled.denominator and q&1):q+=1
 if q==1<<24:q>>=1;e+=1
 return sign|((e+127)<<23)|(q-(1<<23))
def rational(bits):
 sign=-1 if bits>>31 else 1;e=((bits>>23)&255)-127
 return sign*Fraction((bits&0x7fffff)+(1<<23))*Fraction(2)**(e-23)
def expected(request):
 bits=binary32(request);v=rational(bits) if bits else Fraction(0)
 v=max(rational(0x3ecccccd),min(rational(0x3f7ff972),v))
 return binary32(v*rational(0x3f7df3b6))
requests=['0.6000','0.5909','0.5600','0.5509','0.4','0.3999','0','-1','0.9999','1','1.1','0.4001','0.9998']
cases=[{'requested':x,'requested_bits':binary32(x),'expected_bits':expected(x),'expected_readback':struct.unpack('<f',struct.pack('<I',expected(x)))[0]} for x in requests]
# Explicit fixed answers independently derived above; catches accidental nominal readback use.
assert expected('0.5600')==0x3f0e368f
rows='\n'.join('{0x%08xu,0x%08xu},'%(x['requested_bits'],x['expected_bits']) for x in cases)
cpp=r'''
#include "threshold_readback.h"
#include <cassert>
#include <limits>
#include <cmath>
using namespace esphome::onju_native_selftest;
float value(uint32_t bits){float v;std::memcpy(&v,&bits,4);return v;}
int main(){
 assert(threshold_bits(0x1.99999ap-2f)==0x3ecccccd);
 assert(threshold_bits(0x1.fff2e4p-1f)==0x3f7ff972);
 assert(threshold_bits(0x1.fbe76cp-1f)==0x3f7df3b6);
 struct Case {uint32_t requested,expected;};Case cases[]={ROWS};
 for(auto c:cases){
  float req=value(c.requested),actual=value(c.expected);
  assert(threshold_bits(expected_threshold_readback(req))==c.expected);
  assert(threshold_readback_matches(req,actual));
  assert(!threshold_readback_matches(req,value(c.expected-1)));
  assert(!threshold_readback_matches(req,value(c.expected+1)));
  assert(!threshold_readback_matches(req,req));
  assert(!threshold_readback_matches(req,std::numeric_limits<float>::quiet_NaN()));
  assert(!threshold_readback_matches(req,std::numeric_limits<float>::infinity()));
 }
 for(float req:{0.6f,0.5909f,0.56f,0.5509f}){
  float actual=expected_threshold_readback(req);
  assert(!threshold_readback_matches(req,expected_threshold_readback(req+0.001f)));
  assert(!threshold_readback_matches(req,expected_threshold_readback(req-0.001f)));
  assert(!threshold_readback_matches(req,req));
  assert(threshold_readback_matches(req,actual));
 }
 for(float req:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()})
  assert(!threshold_readback_matches(req,expected_threshold_readback(req)));
 // Both neighboring inputs at the clamp boundary follow native clamp semantics.
 for(float req:{std::nextafter(0.4f,0.0f),std::nextafter(0.9999f,1.0f)})
  assert(threshold_readback_matches(req,expected_threshold_readback(req)));
}
'''.replace('ROWS',rows).replace('#include <cassert>','#include <cassert>\n#include <initializer_list>')
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'test.cpp').write_text(cpp)
 for opt in ['-O0','-O2']:
  subprocess.run(['g++','-std=c++17',opt,'-Wall','-Wextra','-Werror','-I'+str(d),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
  subprocess.run([str(p/'test')],check=True)
s=(d/'onju_native_selftest.cpp').read_text()
assert s.count('threshold_readback_matches(')==3
assert 'status!=1 || !threshold_readback_matches(requested,actual)' in s
assert 'if(!threshold_readback_matches(0.5600f,actual))' in s
assert 'valid=valid&&threshold_readback_matches(0.5600f,readback)' in s
assert '0.00001f' not in s
print(json.dumps({'PASS':True,'tolerance_ULP':0,'cases':cases,'host_optimizations':['O0','O2'],'native_runtime_test':'NOT RUN'},indent=2))
