#pragma once 
#include "timestamp.h"
#include "channel.h"
#include <set>
#include <vector>
#include <functional>
#include <cassert>
#include <atomic>

namespace net {
    class EventLoop;
    class Timer;
    class TimerQueue;
    // 定时任务唯一标识，并且能够通过这个ID找到定时任务
    class TimerId {
        public:
            TimerId(Timer *timer, int64_t seq)
                : _sequence(seq)
                , _timer(timer) {}
        private:
            friend class TimerQueue;
            int64_t _sequence; //定时任务唯一ID
            Timer *_timer; //定时任务对象指针
    };
    typedef std::function<void()> TimerCallback;
    // 定时任务类：超时后要做什么，什么时候超时，是否是重复性任务
    class Timer {
        public:
            Timer(TimerCallback functor, Timestamp when, double interval)
                : _callback(std::move(functor))
                , _expired(when)
                , _repeated(interval > 0)
                , _interval(interval)
                , _sequence(_numCreated.fetch_add(1)) {}
            // 执行定时任务
            void run() { _callback(); }
            int64_t sequence() { return _sequence; }
            //获取过期时间
            Timestamp expired() { return _expired; }
            //判断是否是重复性任务
            bool repeated() { return _repeated; }
            //获取重复性任务间隔时间
            double interval() { return _interval; }
            //根据当前系统时间重置重复性任务的过期时间
            void restart(Timestamp now) {
                assert(_repeated == true);
                _expired = addTime(now , _interval);
            }
        private:
            TimerCallback _callback; //定时任务要执行的操作
            Timestamp _expired; //任务的过期时间
            bool _repeated;  // 表示任务是否是重复性任务
            double _interval; // 重复性任务间隔时间
            int64_t _sequence;
            static std::atomic<int64_t> _numCreated; //递增序号
    };

    // 创建定时器，获取定时器描述符
    int createTimerfd();
    // 计算 when - now 的时间差  ---有可能要根据这个时间差重置定时器超时通知时间
    struct timespec howMuchTimeFromNow(Timestamp when);
    // 读取定时器时间数据（超时次数，8B） read
    void readTimerfd(int timerfd, Timestamp now);
    // 重置定时器超时通知时间
    void resetTimerfd(int timerfd, Timestamp expiration);

    // 管理所有的定时任务，包含超时事件的感知，能够快速找到超时任务
    class TimerQueue {
            typedef std::pair<Timestamp, Timer*> Entry;
            typedef std::set<Entry> TimerList;
        public:
            TimerQueue(EventLoop *loop);
            ~TimerQueue();
            // 1. 添加定时任务
            TimerId addTimer(TimerCallback functor, Timestamp when, double interval);
            // 2. 取消定时任务
            void cancelTimer(TimerId tid);
        private:
            // 在loop线程中进行实际的添加/取消操作，保证成员操作的线程安全
            void addTimerInLoop(Timer *timer);
            void cancelTimerInLoop(TimerId tid);
            // 新增定时任务，返回标志：标识是否需要重新设置定时器超时时间
            bool insert(Timer *timer);
            // 过期任务的处理
            // 获取所有过期的定时任务
            std::vector<Entry> getExpired(Timestamp now);
            // 重置过期的定时任务：针对当前过期的任务，找出重复性任务，重新添加到任务池中
            void reset(std::vector<Entry> &list, Timestamp now);
            // 超时事件的处理
            void handleRead();
        private:
            EventLoop *_loop; //时间循环对象
            int _timerfd;  //定时器描述符
            Channel _timerChannel; // 事件描述符对应的事件处理器
            // std::set<std::pair<Timestamp, Timer*>> _timers;
            TimerList _timers;
            std::atomic<bool> _callingExpiredTimers;
            std::set<Timer*> _activeTimers; // 为了快速找到定时任务，判断定时任务是否在任务池中
            std::set<Timer*> _cancelTimers; // 取消任务池
        };
}