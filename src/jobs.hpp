#pragma once
#include <cstddef>
#include <functional>
#include <future>
#include <memory>

namespace ax {
// Persistent worker pool; tasks may submit, while nested parallel loops execute locally.
class Jobs {
public:
    Jobs();
    ~Jobs();
    Jobs(const Jobs&)=delete;
    Jobs& operator=(const Jobs&)=delete;
    std::future<void> submit(std::function<void()> task);
    void parallelFor(std::size_t count,const std::function<void(std::size_t)>& task);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
