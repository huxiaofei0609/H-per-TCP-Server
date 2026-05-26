#include "timer.h"
#include "eventloop.h"
#include "channel.h"
#include "details.h"
#include <sys/timerfd.h>
#include <cassert>
#include <cstring>
#include <errno.h>

namespace net {
    std::atomic<int64_t> Timer::_numCreated = 0;
    // 创建定时器，获取定时器描述符
    int createTimerfd() {
        int fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        if (fd < 0) {
            LOG_FATAL("timerfd_create ERROR");
        }
        return fd;
    }
    // 计算 when - now 的时间差  ---有可能要根据这个时间差重置定时器超时通知时间
    struct timespec howMuchTimeFromNow(Timestamp when) {
        Timestamp now = Timestamp::now();
        int64_t detal = when.microSecondsSinceEpoch() - now.microSecondsSinceEpoch();
        if (detal < 100) { detal = 100; }
        struct timespec retval;
        retval.tv_sec = detal / Timestamp::microSecondsPerSecond;
        retval.tv_nsec = (detal % Timestamp::microSecondsPerSecond) * 1000;
        return retval;
    }
    // 读取定时器时间数据（超时次数，8B） read
    void readTimerfd(int timerfd, Timestamp now){
        // 定时器描述符读取数据，需要读取8字节数据，读取到的数据是超时的次数
        int64_t val;
        ssize_t ret = ::read(timerfd, &val, sizeof(val));
        if (ret < 0) {
            LOG_ERROR("readTimerfd ERROR");
        }
    }
    // 重置定时器超时通知时间: expiration 是最近的定时任务的超时时间
    void resetTimerfd(int timerfd, Timestamp expiration){
        // int timerfd_settime(int fd, int flags, const struct itimerspec *new_value, struct itimerspec *_Nullable old_value);
        struct itimerspec its;
        memset(&its, 0x00, sizeof(its));
        its.it_value = howMuchTimeFromNow(expiration);
        int ret = timerfd_settime(timerfd, 0, &its, NULL);
        if (ret < 0) {
            LOG_ERROR("resetTimerfd ERROR: %s", strerror(errno));
        }
    }

    // 初始化成员，将定时器添加读事件监控
    TimerQueue::TimerQueue(EventLoop *loop)
        : _loop(loop)
        , _timerfd(createTimerfd())
        , _timerChannel(loop, _timerfd)
        , _callingExpiredTimers(false) {
        _timerChannel.setReadCallback(std::bind(&TimerQueue::handleRead, this));
        _timerChannel.enableReading(); //启动描述符的读事件监控
    }
    // 清理资源： 解除描述符监控，移除监控，关闭描述符, 释放当前还没有触发的定时任务
    TimerQueue::~TimerQueue(){
        _timerChannel.disableAll();
        _timerChannel.remove();
        ::close(_timerfd);
        for (auto &entry : _timers) {
            delete entry.second;
        }
    }
    // 1. 添加定时任务：new定时任务，将定时任务添加到任务池中， 返回任务ID
    TimerId TimerQueue::addTimer(TimerCallback functor, Timestamp when, double interval){
        Timer *timer = new Timer(std::move(functor), when, interval);
        _loop->runInLoop(std::bind(&TimerQueue::addTimerInLoop, this, timer));
        return TimerId(timer, timer->sequence());
    }
    // 2. 取消定时任务
    void TimerQueue::cancelTimer(TimerId tid){
        _loop->runInLoop(std::bind(&TimerQueue::cancelTimerInLoop, this, tid));
    }
    // 在loop线程中进行实际的添加/取消操作，保证成员操作的线程安全
    void TimerQueue::addTimerInLoop(Timer *timer){
        _loop->assertInLoopThread();
        // 调用insert插入定时任务，根据返回值判断是否需要重置定时器超时时间
        bool changed = insert(timer);
        if (changed) {
            // 获取定时任务的超时时间，重置定时器
            resetTimerfd(_timerfd, timer->expired());
        }
    }
    void TimerQueue::cancelTimerInLoop(TimerId tid) {
        _loop->assertInLoopThread();
        // 1. 从任务池中删除定时任务
        assert(_activeTimers.size() == _timers.size());
        if (_activeTimers.find(tid._timer) != _activeTimers.end()) {
            Entry entry(tid._timer->expired(), tid._timer);
            _timers.erase(entry);
            _activeTimers.erase(tid._timer);
            delete tid._timer; 
        }else if (_callingExpiredTimers == true) {
            // 2. 取消任务的时候，任务不在任务池中，而是取消的任务就是当前正在处理的超时任务（在内部取消了自己）
            //   将任务添加到取消池中
            _cancelTimers.insert(tid._timer);
        }
        assert(_activeTimers.size() == _timers.size());
    }
    // 新增定时任务，返回标志：标识是否需要重新设置定时器超时时间
    bool TimerQueue::insert(Timer *timer){
        _loop->assertInLoopThread();
        assert(_activeTimers.size() == _timers.size());
        bool changed = false;
        Timestamp t = timer->expired();
        //2. 如果添加的节点就是最小节点，意味着需要重置定时器
        if (_timers.empty() || t < _timers.begin()->second->expired()) {
            changed = true;
        }
        //1. 将任务向任务池，和查找池中各自添加一份
        auto ret1 = _timers.insert(Entry(t, timer));
        assert(ret1.second);
        auto ret2 = _activeTimers.insert(timer);
        assert(ret2.second);
        assert(_activeTimers.size() == _timers.size());
        return changed;
    }
    // 过期任务的处理
    void TimerQueue::handleRead(){
        _loop->assertInLoopThread();
        Timestamp now = Timestamp::now();
        // 1. 读取超时事件数据
        readTimerfd(_timerfd, now);
        // 2. 获取所有的超时任务： 以当前时间构造一个entry对象，从_timers查找比它小的节点
        std::vector<Entry> expireds = getExpired(now);
        // 3. 执行处理所有的定时任务：回调任务中的回调函数
        _callingExpiredTimers = true;
        _cancelTimers.clear(); //清空以前的特殊取消数据
        for (auto &entry : expireds) {
            entry.second->run();
        }
        _callingExpiredTimers = false;
        // 4. 重置定时任务：将重复性的定时任务，重置时间后，重新添加到任务池中
        reset(expireds, now);
    }
    // 获取所有过期的定时任务
    std::vector<TimerQueue::Entry> TimerQueue::getExpired(Timestamp now){
        assert(_activeTimers.size() == _timers.size());
        // 任务池用的是红黑树，获取过期任务，就是找到小于当前时间节点的数据节点
        std::vector<TimerQueue::Entry> retval;
        // 1. 根据当前时间，组织一个entry节点, 必须是最大的时间节点
        TimerQueue::Entry entry(now, (Timer*)UINTPTR_MAX);
        // 2. 根据组织的entry节点从任务池中取出所有小于该节点的数据
        auto end = _timers.lower_bound(entry); //获取到第一个大于等于entry的节点，小于end的节点都是过期任务节点
        // 要么end等于末尾：要么任务池是空的，要么所有任务都是过期任务， 要么end这个节点的过期时间必然大于当前时间
        assert(end == _timers.end() || now < end->first);
        std::copy(_timers.begin(), end, std::back_inserter(retval));
        // 3. 从任务池 && 查找池中删除这些节点
        _timers.erase(_timers.begin(), end);
        for (const auto& it: retval) {
            int n = _activeTimers.erase(it.second);
            assert(n == 1);
        }
        assert(_activeTimers.size() == _timers.size());
        // 4. 返回结果
        return retval;
    }
    // 重置过期的定时任务：针对当前过期的任务，找出重复性任务，重新添加到任务池中
    void TimerQueue::reset(std::vector<Entry> &list, Timestamp now){
        // 遍历过期任务，判断是否是重复性任务
        for (auto& entry : list) {
            // 如果是重复性任务，且没有被取消，则重置过期时间，重新添加到任务池
            if (entry.second->repeated() && _cancelTimers.find(entry.second) == _cancelTimers.end()) {
                entry.second->restart(now);
                _timers.insert(Entry(entry.second->expired(), entry.second));
                _activeTimers.insert(entry.second);
            } else {
                // 如果不是，则释放任务节点
                delete entry.second;
            }
        }
        // 从任务池中找到最小的节点，将这个节点的过期时间，设置为定时器的通知时间
        Timestamp t; //这个变量是一个无效时间
        if (!_timers.empty()) {
            t = _timers.begin()->second->expired();
        }
        if (t.valid()) {
            resetTimerfd(_timerfd, t);
        }
    }
    // 超时事件的处理
}