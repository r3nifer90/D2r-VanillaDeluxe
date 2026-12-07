#include "fragment.h"
#include <cassert>
using namespace inspect;
int main() {
    Target t{88,UnitType::Monster,12};
    Equipment items{}, result{};
    items[2]={42,std::string(1820,'A')+"\nŻycie +8"};
    items[7]={43,"Pas"};
    Bytes data, msg;
    assert(encode(t,items,data));
    SnapshotReceiver r(t);
    for(size_t i=(data.size()-1)/chunkSize+1;i-->0;) {
        assert(makeFragment(data,t.request,i,msg));
        assert(msg.size()<=224);
        assert(r.accept(msg.data(),msg.size(),result)==
            (i ? SnapshotReceiver::Status::Pending : SnapshotReceiver::Status::Ready));
        if(i) assert(r.accept(msg.data(),msg.size(),result)==SnapshotReceiver::Status::Pending);
    }
    assert(result[2].tooltip==items[2].tooltip && result[7].code==43 && !result[0].code);
    SnapshotReceiver wrong({89,t.type,t.unit});
    assert(wrong.accept(msg.data(),msg.size(),result)==SnapshotReceiver::Status::Rejected);
    assert(!makeFragment(data,88,size_t(-1),msg));
    Equipment empty{};
    assert(encode(t,empty,data) && makeFragment(data,88,0,msg));
    SnapshotReceiver next(t);
    assert(next.accept(msg.data(),msg.size(),result)==SnapshotReceiver::Status::Ready && !result[2].code);
}
