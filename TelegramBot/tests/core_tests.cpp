#include "core.hpp"
#include <stdexcept>
#include <iostream>
struct Store : app::StateStore {
    app::State state;
    bool fail = false;
    app::State load() override { return state; }
    void save(const app::State& s) override { if (fail) throw std::runtime_error("storage failure"); state=s; }
};
void check(bool x) { if (!x) throw std::runtime_error("test failed"); }
int main() {
    using namespace app;
    check(detectStatus("В ПУТИ")=="в пути");
    check(detectStatus("НА МЕСТЕ")=="на месте");
    check(detectStatus("ЗАВТРА @user")=="завтра");
    check(detectStatus("привет").empty());
    check(lower("ЁЖ ABC")=="ёж abc");
    std::tm t{}; t.tm_year=126; t.tm_mon=0; t.tm_mday=2; t.tm_hour=8; t.tm_isdst=-1;
    const auto now=std::mktime(&t);
    check(latestSlot(now)=="2026-01-02 07:55");
    Store store;
    Identity admin{"telegram","1"}, other{"vk","1"};
    Key tg{"telegram","42","5"}, vk{"vk","42","5"};
    Service service(store,admin,now);
    check(service.registerTopic(other,tg,"A")==Result::forbidden);
    check(service.registerTopic(admin,tg,"A")==Result::ok);
    check(service.registerTopic(admin,vk,"B")==Result::ok);
    check(service.ingestText(tg,"В ПУТИ")==Result::ok);
    check(service.ingestText({"telegram","42","6"},"в пути")==Result::notFound);
    check(!service.report(other));
    auto rows=service.report(admin);
    check(rows && rows->size()==2 && rows->at(0).status=="в пути" && rows->at(1).status.empty());
    store.fail=true;
    bool failed=false;
    try { service.ingestText(vk,"на месте"); } catch (...) { failed=true; }
    check(failed && service.report(admin)->at(1).status.empty());
    store.fail=false;
    check(service.ingestText(vk,"на месте")==Result::ok);
    t.tm_hour=9; t.tm_min=0; auto later=std::mktime(&t);
    auto due=service.due(later);
    check(due && due->rows.size()==2 && due->slot=="2026-01-02 09:00");
    check(service.complete(due->slot,later)==Result::ok);
    check(!service.due(later));
    Service restarted(store,admin,later);
    check(restarted.report(admin)->size()==2 && restarted.report(admin)->at(0).status.empty());
    check(restarted.unregisterTopic(other,tg)==Result::forbidden);
    check(restarted.unregisterTopic(admin,tg)==Result::ok);
    std::cout<<"Core tests passed\n";
}
