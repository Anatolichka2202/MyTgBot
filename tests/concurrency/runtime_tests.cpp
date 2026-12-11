#include "oko/runtime.hpp"
#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>
using namespace oko::runtime;
using namespace std::chrono_literals;
namespace {
void check(bool v, const char* message) { if (!v) throw std::runtime_error(message); }
template<class Pred> void wait(Pred pred) {
    const auto end = Clock::now()+5s;
    while (!pred()) { if (Clock::now() >= end) throw std::runtime_error("wait timeout"); std::this_thread::sleep_for(1ms); }
}
void gate(std::atomic<bool>& open, std::stop_token stop) {
    while (!open.load() && !stop.stop_requested()) std::this_thread::sleep_for(1ms);
}
Task noop = [](std::stop_token) {};
Options priority(Priority p) { Options o; o.priority=p; return o; }
TaskId add(Runtime& r, Task t, Options o = {}) {
    auto s=r.try_submit(std::move(t),o); check(s.status==SubmitStatus::Accepted,"submit failed"); return s.id;
}
void invariant(const Metrics& m) {
    std::size_t pending=0; for(auto v:m.ready) pending+=v; for(auto v:m.scheduled) pending+=v;
    check(m.accepted==m.completed+m.failed+m.cancelled+m.expired+m.active+pending,"accounting invariant");
}
void saturation() {
    std::atomic<bool> open=false;
    Runtime r({1,4,1}); add(r,[&](auto s){gate(open,s);}); wait([&]{return r.metrics().active==1;});
    for(int i=0;i<2;++i) add(r,noop);
    Options delayed; delayed.not_before=Clock::now()+1h;
    auto delayed_id=add(r,noop,delayed);
    check(r.try_submit(noop).status==SubmitStatus::Full,"reserve violated");
    add(r,noop,priority(Priority::Critical));
    check(r.try_submit(noop,priority(Priority::Critical)).status==SubmitStatus::Full,"bound violated");
    auto m=r.metrics(); check(m.peak_pending==4 && m.full==2 && m.ready[2]==2 && m.scheduled[2]==1,"depth/rejected metrics"); invariant(m);
    check(r.cancel(delayed_id),"release delayed capacity");
    check(r.try_submit(noop,priority(Priority::Critical)).status==SubmitStatus::Accepted,"released capacity");
    open=true; r.shutdown(); m=r.metrics(); check(m.completed==5 && m.cancelled==1,"drain lost tasks");
    check(m.execution_total>=m.execution_max && m.execution_max>Clock::duration::zero() && m.wait_total>=m.wait_max,"timing metrics"); invariant(m);
}
void fairness() {
    std::atomic<bool> open=false; std::vector<int> order;
    Runtime r({1,64,0}); add(r,[&](auto s){gate(open,s);},priority(Priority::Critical)); wait([&]{return r.metrics().active==1;});
    for(int p=0;p<4;++p) for(int i=0;i<15;++i)
        add(r,[&,p,i](auto){order.push_back(p*100+i);},priority(static_cast<Priority>(p)));
    open=true; r.shutdown(); check(order.size()==60,"fairness lost tasks");
    std::array<int,4> count{}; for(int i=0;i<15;++i) ++count[static_cast<std::size_t>(order[static_cast<std::size_t>(i)]/100)];
    check(count==std::array<int,4>{8,4,2,1},"weighted cycle");
    count={}; for(int v:order) {auto p=static_cast<std::size_t>(v/100); check(v%100==count[p]++,"FIFO violated");}
    invariant(r.metrics());
}
void cancellation() {
    std::atomic<bool> open=false, observed=false, registered=false, callback=false; std::atomic<int> unexpected=0;
    Runtime r({1,8,0}); auto active=add(r,[&](auto s){
        std::stop_callback cb(s,[&]{ (void)r.metrics(); callback=true; });
        registered=true; gate(open,s); observed=s.stop_requested();
    }); wait([&]{return registered.load();});
    auto queued=add(r,[&](auto){++unexpected;}); Options o; o.not_before=Clock::now()+1h;
    auto delayed=add(r,[&](auto){++unexpected;},o);
    check(r.cancel(queued) && r.cancel(delayed) && r.cancel(active),"cancel failed");
    check(!r.cancel(queued) && !r.cancel(delayed),"duplicate cancellation");
    r.shutdown(); auto m=r.metrics(); check(observed && callback && unexpected==0 && m.cancelled==3,"cancel semantics"); invariant(m);
}
void scheduler() {
    std::atomic<bool> too_early=false, ran=false, late=false, open=false;
    Runtime r({1,8,0}); Options later; later.not_before=Clock::now()+1h;
    auto later_id=add(r,[&](auto){late=true;},later);
    Options sooner; sooner.not_before=Clock::now()+40ms;
    add(r,[&](auto){too_early=Clock::now()<sooner.not_before; ran=true;},sooner);
    wait([&]{return ran.load() && r.metrics().completed==1;}); check(!too_early && !late,"timer ordering");
    check(r.cancel(later_id),"scheduled cancellation");
    add(r,[&](auto s){gate(open,s);}); wait([&]{return r.metrics().active==1;});
    Options expiry; expiry.deadline=Clock::now()+20ms; add(r,[&](auto){late=true;},expiry);
    std::this_thread::sleep_until(*expiry.deadline+5ms); open=true; r.shutdown();
    auto m=r.metrics(); check(!late && m.promoted==1 && m.expired==1 && m.started==2,"deadline metrics"); invariant(m);
}
void exceptions() {
    Runtime r({2,8,0}); add(r,[](auto){throw std::runtime_error("task error");}); add(r,noop); r.shutdown();
    auto m=r.metrics(); check(m.failed==1 && m.completed==1 && m.started==2,"exception containment"); invariant(m);
}
void shutdown_test() {
    std::atomic<bool> open=false, stopped=false; std::atomic<int> unexpected=0;
    Runtime r({1,8,0}); add(r,[&](auto s){gate(open,s); stopped=s.stop_requested();}); wait([&]{return r.metrics().active==1;});
    add(r,[&](auto){++unexpected;}); Options o; o.not_before=Clock::now()+1h; add(r,[&](auto){++unexpected;},o);
    r.shutdown(ShutdownMode::CancelPending); r.shutdown(); auto m=r.metrics();
    check(stopped && unexpected==0 && m.cancelled==3 && !m.active,"cancel shutdown");
    check(r.try_submit(noop).status==SubmitStatus::Closed,"closed admission"); invariant(r.metrics());
    { Runtime drain({1,8,0}); add(drain,noop); add(drain,noop,o); drain.shutdown(); m=drain.metrics(); check(m.completed==1 && m.cancelled==1,"drain semantics"); invariant(m); }
}
void concurrent() {
    std::atomic<int> executed=0; std::atomic<bool> bad=false;
    Runtime r({4,32,4}); std::vector<std::jthread> producers;
    for(int p=0;p<4;++p) producers.emplace_back([&,p]{for(int i=0;i<250;++i) {
        for(;;) {auto s=r.try_submit([&](auto){++executed;},priority(static_cast<Priority>(p)));
            if(s.status==SubmitStatus::Accepted) break;
            if(s.status!=SubmitStatus::Full) {bad=true; return;} std::this_thread::yield();}
    }});
    for(auto& p:producers) p.join();
    r.shutdown(); auto m=r.metrics();
    check(!bad && executed==1000 && m.completed==1000 && m.peak_pending<=32,"concurrent producers"); invariant(m);
}
void isolation() {
    std::atomic<bool> open=false, critical=false;
    Runtime r({2,8,0}); add(r,[&](auto s){gate(open,s);},priority(Priority::Background)); wait([&]{return r.metrics().active==1;});
    add(r,[&](auto){critical=true;},priority(Priority::Critical)); wait([&]{return critical.load();});
    check(!open,"background gate unexpectedly opened"); open=true; r.shutdown(); invariant(r.metrics());
}
void validation() {
    bool caught=false; try {Runtime r({0,1,0});} catch(const std::invalid_argument&) {caught=true;} check(caught,"invalid config");
    Runtime r({1,4,0}); check(r.try_submit({}).status==SubmitStatus::Invalid,"empty task");
    Options o; o.priority=static_cast<Priority>(9); check(r.try_submit(noop,o).status==SubmitStatus::Invalid,"bad priority");
    o=Options{}; o.not_before=Clock::now()+1s; o.deadline=o.not_before; check(r.try_submit(noop,o).status==SubmitStatus::Invalid,"invalid window");
    r.shutdown(); check(r.metrics().invalid==3,"invalid metric"); invariant(r.metrics());
}
}
int main(int argc,char** argv) {
    const std::pair<std::string_view,void(*)()> tests[]={{"saturation",saturation},{"fairness",fairness},{"cancellation",cancellation},{"scheduler",scheduler},{"exceptions",exceptions},{"shutdown",shutdown_test},{"concurrent",concurrent},{"isolation",isolation},{"validation",validation}};
    try {bool found=false; for(auto [name,fn]:tests) if(argc==1 || name==argv[1]) {found=true; fn(); std::cout<<name<<" PASS\n";} if(!found) throw std::invalid_argument("unknown test scenario"); }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n'; return 1;} return 0;
}
