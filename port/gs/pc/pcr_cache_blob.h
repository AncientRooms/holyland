#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
namespace pcr {
// Leave room for the file header on 32-bit targets.
constexpr size_t cache_limit = sizeof(size_t) >= 8 ? size_t(4ull << 30) : size_t(1u << 30);
inline bool cache_capacity_ok(size_t bytes, size_t limit) {
    return bytes && limit >= 24 && bytes <= limit - 24;
}
enum class CacheRead { ok, incomplete, error };
inline uint64_t cache_blob_hash(const uint8_t *data,size_t bytes){
    uint64_t hash=0xcbf29ce484222325ull;
    for(size_t i=0;i<bytes;i++)hash=(hash*0x100000001b3ull)^data[i];
    return hash;
}
// Match Granite's UUID + checksum + Vulkan cache payload format, using the
// actual byte count returned by the second query, not the earlier estimate.
template<class Query> bool read_cache_blob(Query query,const uint8_t uuid[16],
    size_t maximum,std::vector<uint8_t> &out){
    for(int attempt=0;attempt<3;attempt++){
        size_t capacity=0;
        if(query(&capacity,nullptr)!=CacheRead::ok||!cache_capacity_ok(capacity,maximum))return false;
        out.resize(capacity+24);size_t written=capacity;
        CacheRead result=query(&written,out.data()+24);
        if(result==CacheRead::incomplete)continue;
        if(result!=CacheRead::ok||written>capacity)return false;
        out.resize(written+24);std::memcpy(out.data(),uuid,16);
        uint64_t hash=cache_blob_hash(out.data()+24,written);
        std::memcpy(out.data()+16,&hash,8);return true;
    }
    return false;
}
// Old writers hashed the returned prefix but wrote zero-filled allocation
// padding too. Recover only a checksum-verified prefix with an all-zero tail.
inline bool repair_cache_padding(std::vector<uint8_t> &blob){
    if(blob.size()<24)return false;
    uint64_t expected;std::memcpy(&expected,blob.data()+16,8);
    uint64_t hash=0xcbf29ce484222325ull;
    for(size_t i=24;i<blob.size();i++){
        hash=(hash*0x100000001b3ull)^blob[i];
        if(hash==expected){
            for(size_t j=i+1;j<blob.size();j++)if(blob[j])return false;
            blob.resize(i+1);return true;
        }
    }
    return false;
}
}
