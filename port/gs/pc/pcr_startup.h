#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
namespace pcr {
// Exclusively serialize the driver's cache only between warm-up jobs.
class PipelineCheckpoint {
    std::mutex lock;
    std::condition_variable wake;
    bool saving=false;
    unsigned active=0;
public:
    bool enter(const std::atomic<bool> &stop){
        std::unique_lock<std::mutex> hold(lock);
        wake.wait(hold,[&]{return !saving||stop.load();});
        if(stop)return false;
        ++active;return true;
    }
    void leave(){
        {std::lock_guard<std::mutex> hold(lock);--active;}
        wake.notify_all();
    }
    void notify_stop(){wake.notify_all();}
    template<class Save> void checkpoint(Save save){
        std::unique_lock<std::mutex> hold(lock);
        saving=true;
        wake.wait(hold,[&]{return active==0;});
        save();
        saving=false;
        hold.unlock();wake.notify_all();
    }
};
}
