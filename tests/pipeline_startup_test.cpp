#include "../port/gs/pc/pcr_startup.h"
#include "../port/gs/pc/pcr_cache_blob.h"
#include <future>
#include <cstdio>
#undef NDEBUG
#include <cassert>
using namespace std::chrono_literals;
int main(){
    uint8_t uuid[16]={1,2,3};std::vector<uint8_t> blob;
    if (sizeof(size_t) >= 8) {
        assert(pcr::cache_capacity_ok(1073741824u, pcr::cache_limit));
        assert(pcr::cache_capacity_ok(2147483648u, pcr::cache_limit));
    }
    assert(pcr::cache_capacity_ok(pcr::cache_limit - 24, pcr::cache_limit));
    assert(!pcr::cache_capacity_ok(pcr::cache_limit - 23, pcr::cache_limit));
    assert(!pcr::cache_capacity_ok(1, 16));
    // Reproduce the real Intel cache: estimate 512 bytes, return only 288.
    int calls=0;
    assert(pcr::read_cache_blob([&](size_t *n,void *dst){
        ++calls;if(!dst){*n=512;return pcr::CacheRead::ok;}
        assert(*n==512);std::memset(dst,7,288);*n=288;return pcr::CacheRead::ok;
    },uuid,4096,blob));
    assert(calls==2&&blob.size()==312);
    uint64_t hash;std::memcpy(&hash,blob.data()+16,8);
    assert(hash==pcr::cache_blob_hash(blob.data()+24,288));
    auto padded=blob;padded.resize(blob.size()+224,0);
    assert(pcr::repair_cache_padding(padded)&&padded==blob);
    auto damaged=blob;damaged[28]^=1;assert(!pcr::repair_cache_padding(damaged));
    calls=0;
    assert(pcr::read_cache_blob([&](size_t *n,void *dst){
        if(!dst){*n=32;return pcr::CacheRead::ok;}
        if(++calls==1)return pcr::CacheRead::incomplete;
        std::memset(dst,9,32);*n=32;return pcr::CacheRead::ok;
    },uuid,4096,blob));
    assert(calls==2&&blob.size()==56);
    assert(!pcr::read_cache_blob([](size_t *n,void*){*n=5000;return pcr::CacheRead::ok;},uuid,4096,blob));
    pcr::PipelineCheckpoint gate;std::atomic<bool> stop{false};
    assert(gate.enter(stop));assert(gate.enter(stop));
    std::promise<void> writing,release;auto released=release.get_future();
    auto saved=std::async(std::launch::async,[&]{gate.checkpoint([&]{writing.set_value();released.wait();});});
    auto begun=writing.get_future();
    assert(begun.wait_for(20ms)==std::future_status::timeout);
    gate.leave();assert(begun.wait_for(20ms)==std::future_status::timeout);
    gate.leave();assert(begun.wait_for(2s)==std::future_status::ready);
    auto worker=std::async(std::launch::async,[&]{bool entered=gate.enter(stop);if(entered)gate.leave();return entered;});
    assert(worker.wait_for(20ms)==std::future_status::timeout);
    release.set_value();saved.get();assert(worker.get());
    stop=true;gate.notify_stop();assert(!gate.enter(stop));
    puts("PASS: actual cache byte counts, checksum repair, incomplete snapshots and bounds, safe checkpoints, worker exclusion/resume and shutdown.");
}
