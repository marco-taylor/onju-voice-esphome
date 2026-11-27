from pathlib import Path
import runpy,subprocess
# Reuse the actual-component ASAN/UBSAN fixture and native API stubs.
f=runpy.run_path(str(Path(__file__).with_name('test_wakenet_lifecycle.py')))
code=f['code'].split('int main(){',1)[0]+r'''
int main(){
 Rig r;r.w.set_heap_context([]{return uint64_t(0x123456789abcdef0ULL);});
 const auto initial=heap_info_reads;r.w.heap_snapshot(1);assert(heap_info_reads==initial);
 r.w.start_diag_.generation=2;r.w.heap_snapshot(1);
 assert(r.w.heap_published_==1&&heap_walks==1&&heap_info_reads==initial+4);
 auto&s=r.w.heap_snapshots_[0];assert(s.generation==2&&s.primary.total_free_bytes==210000&&s.tasks==7&&s.context==0x123456789abcdef0ULL);
 auto&g=r.w.heap_regions_[0][0];assert(g.start==0x1000&&g.free_payload==2100&&g.free_blocks==2&&g.allocated_blocks==2&&g.largest_raw==2000&&g.largest_ptr==0x1200);
 const auto reads=heap_info_reads;r.w.heap_snapshot(1);assert(heap_info_reads==reads&&heap_walks==1);
 for(unsigned id:{2,3,4,5,6})r.w.heap_snapshot(id);
 assert(r.w.heap_snapshots_[5].generation==3&&r.w.heap_published_==63);
 r.w.heap_snapshot(7);assert(r.w.heap_published_==63);
 r.w.start_diag_.generation=3;heap_walk_regions=5;r.w.heap_snapshot(7);r.w.heap_snapshot(8);
 assert(r.w.heap_published_==255&&heap_walks==2&&r.w.heap_region_overflow_==2);
 const auto done=heap_info_reads;for(unsigned id=0;id<10;id++)r.w.heap_snapshot(id);assert(heap_info_reads==done);
 static_assert(sizeof(r.w.heap_snapshots_)+sizeof(r.w.heap_regions_)+sizeof(r.w.heap_extra_pools_)+sizeof(r.w.heap_context_)+16<1024);
 assert(!r.w.ready_&&r.mic.starts==0&&creates==0); // Snapshots never start audio.
}
'''
out=f['out'];(out/'heap_test.cpp').write_text(code)
subprocess.run(['g++','-std=c++17','-pthread','-fsanitize=address,undefined','-g','-I'+str(f['inc']),'-I'+f['src'],str(out/'heap_test.cpp'),'-o',str(out/'heap_test')],check=True)
subprocess.run([str(out/'heap_test')],check=True,timeout=15)
print('PASS actual snapshot implementation: generation gates, once-only, release/acquire publication, pool scans, region geometry/edges, bounded overflow, no audio start, state below1KiB')
