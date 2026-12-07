#pragma once
#include "equipment_snapshot.h"
#include <algorithm>

namespace inspect {
// Bind one instance to the peer and target selected by the local UI.
// Reset it on disconnect, close, timeout or target change.
constexpr size_t messageLimit = 224;
constexpr size_t headerSize = 12;
constexpr size_t chunkSize = messageLimit - headerSize;
constexpr size_t snapshotLimit = 11 + 10 * (9 + 65535);

inline bool makeFragment(const Bytes& data, uint32_t request, size_t index, Bytes& out) {
    if (!request || data.size() < 11 || data.size() > snapshotLimit ||
        index > (data.size()-1)/chunkSize) return false;
    size_t pos = index * chunkSize;
    Bytes msg;
    put32(msg, request);
    put32(msg, static_cast<uint32_t>(data.size()));
    put32(msg, static_cast<uint32_t>(index));
    msg.insert(msg.end(), data.begin()+pos, data.begin()+std::min(pos+chunkSize,data.size()));
    out.swap(msg);
    return true;
}

class SnapshotReceiver {
    Bytes storage;
    std::vector<bool> seen;
    size_t count{};
    bool done{};
    Target target;
public:
    explicit SnapshotReceiver(Target expected) : target(expected) {}
    enum class Status { Rejected, Pending, Ready };
    Status accept(const uint8_t* msg, size_t size, Equipment& result) {
        if (!msg || done || size <= headerSize || size > messageLimit) return Status::Rejected;
        auto get = [&](size_t p) {
            uint32_t n=0;
            for (unsigned k=0; k<4; ++k) n |= uint32_t(msg[p+k]) << (8*k);
            return n;
        };
        size_t total = get(4), index = get(8);
        if (!target.request || get(0)!=target.request || total<11 || total>snapshotLimit ||
            index>(total-1)/chunkSize || (!storage.empty() && total!=storage.size()))
            return Status::Rejected;
        size_t pos=index*chunkSize, length=std::min(chunkSize,total-pos);
        if (length != size-headerSize) return Status::Rejected;
        if (storage.empty()) {
            storage.resize(total);
            seen.resize((total-1)/chunkSize+1);
        }
        if (seen[index])
            return std::equal(msg+headerSize,msg+size,storage.begin()+pos) ? Status::Pending : Status::Rejected;
        std::copy(msg+headerSize,msg+size,storage.begin()+pos);
        seen[index]=true;
        if (++count != seen.size()) return Status::Pending;
        done=true;
        return decode(storage,target,result) ? Status::Ready : Status::Rejected;
    }
};
}
