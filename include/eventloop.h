#pragma once
#include <vector>
#include <memory>
#include <atomic>
#include <mutex>
#include <functional>
#include <unistd.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include "timestamp.h"
#include "poller.h"
#include "timer.h"
#include <signal.h>
namespace net
{
    class IgnoreSigPipe
    {
        public:
        IgnoreSigPipe()
        {
            signal(SIGPIPE,SIG_IGN);
        }
    };
    static IgnoreSigPipe ignore_pipe;
    const int InitEpollTimeout = 1000;
    class Channel;
    // 事件循环类：事件监控+任务池+定时器
    class EventLoop
    {
    typedef std::function<void()> Functor;

    private:
        typedef std::vector<Channel *> ChannelList;
        bool _looping;                           // 状态描述：描述当前事件循环是否处于循环中
        std::atomic<bool> _quit;                 // 循环退出标志
        bool _eventHandling;                     // 当前是否处理正在处理事件中
        bool _callingPendingFunctors;            // 当前是否处于正在处理任务池中的任务中
        pid_t _threadId;                         // 线程id , pthread_seif, pid_t gettid()
        Timestamp _pollReturnTime;               // poll监控返回时的时间
        std::unique_ptr<Poller> _poller;         // poller监控对象
        std::unique_ptr<TimerQueue> _timerQueue; // 定时器对象,⼀定要在poller之后
        int _wakeupFd;                           // 事件监控唤醒描述符
        std::unique_ptr<Channel> _wakeupChannel; // 循环唤醒描述符对应的channel对象
        // std::any _context; // c++17容器：放置任何类型的数据：保存上下文
        ChannelList _activeChannels;           // channel*数组，用于获取就绪的；channel
        Channel *_currentActiveChannel;        // 从_currentActiveChannel获取当前正在处理的channel
        std::mutex _mutex;                     // 任务池的保护锁
        std::vector<Functor> _pendingFunctors; // 任务池
    public:
        // 初始化成员
        EventLoop();
        ~EventLoop();
        // 循环事件监控:1.开始描述符事件监控。2.处理任务池的任务
        void loop();
        // 设置_quit标志, 如果当前处于事件监控中，就唤醒循环，退出循环（进入下一个loop）
        void quit();
        // 当前就在所在loop线程中则直接执⾏任务，否则就添加到任务池
        void runInLoop(Functor cb);
        // 将任务压入到任务池中，如果当前没有在loop线程中，或者当前处于处理任务池任务状态唤醒
        void queueInLoop(Functor cb);
        // 唤醒事件监控，向wakeupFd写入数据
        void wakeup();
        // 通过poller添加监控
        void updateChannel(Channel * channel);
        // 通过poller移除监控
        void removeChannel(Channel * channel);
        // 通过poller返回管理结果（是否添加过）
        bool hasChannel(Channel * channel);
        // 断言：判断当前操作是否在loop所在的线程中
        void assertInLoopThread();
        // 判断当前操作是否在loop所在的线程中
        bool isInLoopThread() const ;
        //三种不同接口：定点，延迟，循环
        // 通过timer添加指定时间的定时任务
        TimerId runAt(Timestamp time, TimerCallback cb);
        // 通过timer添加延迟N秒的定时任务
        TimerId runAfter(double delay_sec, TimerCallback cb);
        // 通过timer添加循环定时任务
        TimerId runEvery(double interval_sec, TimerCallback cb);

    private:
        // 针对_wakeupFd读取数据
        void handleRead();
        // 针对任务池中的任务进⾏调⽤执⾏（处理）
        void doPendingFunctors();
    };
    class EventLoopThread
    {
        private:
        EventLoop *_loop; //事件循环对象的指针
        std::mutex _mutex;//互斥锁
        std::condition_variable _cond; //条件变量
        std::thread _thread; //线程
        public:
        EventLoopThread();
        ~EventLoopThread();
        EventLoop*startLoop();//获取事件循环对象的指针
        private:
        void threadFunc();//线程入口函数
    };
    class EventLoopThreadPool
    {
        private:
        int _thread_num; //线程数量
        int _next_idx;//负载均衡索引
        EventLoop * _baseloop;  //使用者定义的eventloop对象

        std::vector<std::unique_ptr<EventLoopThread>> _threads;
        std::vector<EventLoop *> _loops;
        public:
        EventLoopThreadPool(EventLoop* baseloop);
        ~EventLoopThreadPool();
        void setThreadNum(int count);
        void start();
        EventLoop* getNextLoop();
    };
}
