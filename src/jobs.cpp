#include "jobs.hpp"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace ax {
namespace { thread_local const Jobs* workerPool=nullptr; }

struct Jobs::Impl{
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<std::packaged_task<void()>> queue;
    std::vector<std::thread> workers;
    bool stopping=false;

    void run(const Jobs* owner){
        workerPool=owner;
        for(;;){
            std::packaged_task<void()> task;
            {
                std::unique_lock<std::mutex> lock(mutex);
                ready.wait(lock,[&]{return stopping||!queue.empty();});
                if(queue.empty())break;
                task=std::move(queue.front());
                queue.pop_front();
            }
            task();
        }
        workerPool=nullptr;
    }
    void stop(){
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping=true;
        }
        ready.notify_all();
        for(auto& worker:workers)worker.join();
    }
};

Jobs::Jobs():impl_(std::make_unique<Impl>()){
    impl_->workers.reserve(2);
    try{
        for(int i=0;i<2;++i)impl_->workers.emplace_back([this]{impl_->run(this);});
    }catch(...){
        impl_->stop();
        throw;
    }
}
Jobs::~Jobs(){impl_->stop();}
std::future<void> Jobs::submit(std::function<void()> work){
    if(!work)throw std::invalid_argument("empty job");
    std::packaged_task<void()> task(std::move(work));
    auto result=task.get_future();
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        if(impl_->stopping)throw std::runtime_error("job system is stopping");
        impl_->queue.push_back(std::move(task));
    }
    impl_->ready.notify_one();
    return result;
}
void Jobs::parallelFor(std::size_t count,const std::function<void(std::size_t)>& work){
    if(count<2 || workerPool==this){
        for(std::size_t i=0;i<count;++i)work(i);
        return;
    }
    // The caller contributes; at most two queued jobs amortize dispatch for every island batch.
    std::atomic_size_t next{0};
    auto run=[&]{
        for(;;){
            auto i=next.fetch_add(1,std::memory_order_relaxed);
            if(i>=count)break;
            work(i);
        }
    };
    std::vector<std::future<void>> wait;
    wait.reserve(2);
    std::exception_ptr error;
    try{
        for(std::size_t i=0;i<std::min(std::size_t(2),count-1);++i)wait.push_back(submit(run));
        run();
    }catch(...){error=std::current_exception();}
    for(auto& job:wait){
        try{job.get();}
        catch(...){if(!error)error=std::current_exception();}
    }
    if(error)std::rethrow_exception(error);
}
}
