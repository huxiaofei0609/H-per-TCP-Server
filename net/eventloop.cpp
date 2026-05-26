#include "eventloop.h"
#include "poller.h"
#include "channel.h"
#include "details.h"
#include <cassert>
#include <cstring>
#include <errno.h>
#include <sys/eventfd.h> 

namespace net {
    int createEventFd() {
        // 创建eventfd对象，用于事件唤醒
        //  EFD_CLOEXEC : fork后在子进程中关闭描述符
        int fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        if (fd < 0) {
            LOG_FATAL("eventfd 失败: %s", strerror(errno));
        }
        return fd;
    }
    void writeEventFd(int fd) {
        uint64_t val = 1;
        ssize_t ret = ::write(fd, &val, sizeof(val));
        if (ret < 0) {
            LOG_ERROR("event fd write error: %s", strerror(errno));
        }
    }
    void readEventFd(int fd) {
        uint64_t val;
        ssize_t ret = ::read(fd, &val, sizeof(val));
        if (ret < 0) {
            LOG_ERROR("event fd read error: %s", strerror(errno));
        }
    }

    EventLoop::EventLoop()
        : _looping(false)
        , _quit(false)
        , _eventHandling(false)
        , _callingPendingFunctors(false)
        , _threadId(::gettid()) //决定了eventloop对象必须在所在线程中实例化
        , _poller(Poller::newDefaultPoller(this))
        , _timerQueue(new TimerQueue(this))
        , _wakeupFd(createEventFd())
        , _wakeupChannel(new Channel(this, _wakeupFd)) {
        // 为_wakeupFd触发的可读事件设置回调处理函数
        _wakeupChannel->setReadCallback(std::bind(&EventLoop::handleRead, this));
        // 将_wakeupFd挂到Poller中进行监控
        _wakeupChannel->enableReading();
    }
    EventLoop::~EventLoop() {
        assert(_looping == false);
        if (_poller->hasChannel(_wakeupChannel.get())) {
            _wakeupChannel->disableAll();
            _wakeupChannel->remove();
        }
        ::close(_wakeupFd);
    }
    // 开始事件循环：1. 开始描述符事件监控 ， 2. 处理任务池的任务
    void EventLoop::loop() {
        _looping = true;
        _quit = false;
        while(!_quit) {
            // 获取就绪描述符channel，进行事件处理
            _activeChannels.clear();
            Timestamp now = _poller->poll(InitEpollTimeout, &_activeChannels);
            _currentActiveChannel = NULL;
            _eventHandling = true;
            for (int i = 0; i < _activeChannels.size(); ++i) {
                _currentActiveChannel = _activeChannels[i]; //拿到就绪channel
                _currentActiveChannel->handleEvent(now);
            }
            _eventHandling = false;
            // 处理任务池中的任务
            doPendingFunctors();
        }
        _looping = false;
    }
    // 设置_quit标志，如果当前处于事件监控中，则唤醒循环，退出循环
    void EventLoop::quit() {
        _quit = true;
        if (!isInLoopThread()) {
            wakeup();
        }
    }
    // 如果当前就在loop所在线程中，就直接执行，否则将任务压入任务池中
    void EventLoop::runInLoop(Functor cb) {
        if (isInLoopThread()) {
            cb();
        }else {
            queueInLoop(cb);
        }
    }
    // 将任务压入任务池中,唤醒事件监控
    void EventLoop::queueInLoop(Functor cb) {
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _pendingFunctors.push_back(std::move(cb));
        }
        // 如果当前没有在loop线程中，或者当前处于处理任务池任务状态则唤醒
        if (_callingPendingFunctors || !isInLoopThread()) {
            wakeup(); //唤醒事件监控
        }
    }
    // 唤醒事件监控：向_wakeupFd写入数据
    void EventLoop::wakeup() {
        writeEventFd(_wakeupFd);
    }
    // 通过poller添加监控
    void EventLoop::updateChannel(Channel* channel) {
        assertInLoopThread();
        _poller->updateChannel(channel);
    }
    // 通过poller移除监控
    void EventLoop::removeChannel(Channel* channel) {
        assertInLoopThread();
        _poller->removeChannel(channel);
    }
    // 判断channel是否添加过监控管理
    bool EventLoop::hasChannel(Channel* channel) {
        assertInLoopThread();
        return _poller->hasChannel(channel);
    }
    // 断言操作：当前的操作是否在loop所在线程中
    void EventLoop::assertInLoopThread() {
        assert(_threadId == ::gettid());
    }
    // 判断当前是否处于loop所在线程中
    bool EventLoop::isInLoopThread() const {
        if (_threadId == ::gettid()) {
            return true;
        }
        return false;
    }
    //针对_wakeupFd读取数据
    void EventLoop::handleRead() {
        readEventFd(_wakeupFd);
    }
    // 处理任务池中的任务
    void EventLoop::doPendingFunctors() {
        _callingPendingFunctors = true;
        std::vector<Functor> functors;
        {
            std::unique_lock<std::mutex> lock(_mutex);
            functors.swap(_pendingFunctors);
        } 
        for (auto &functor : functors) {
            functor();
        }
        _callingPendingFunctors = false;
    }
    //在构造函数中要初始化成员
    TimerId EventLoop::runAt(Timestamp time, TimerCallback cb) {
        return _timerQueue->addTimer(std::move(cb), time, 0);
    }
    // 通过timer添加延迟N秒的定时任务
    TimerId EventLoop::runAfter(double delay_sec, TimerCallback cb) {
        //1. 根据当前系统时间，计算得到超时时间点
        Timestamp when = net::addTime(Timestamp::now(), delay_sec);
        //2. 添加定时任务
        return _timerQueue->addTimer(std::move(cb), when, 0);
    }
    // 通过timer添加循环定时任务
    TimerId EventLoop::runEvery(double interval_sec, TimerCallback cb) {
        Timestamp when = net::addTime(Timestamp::now(), interval_sec);
        return _timerQueue->addTimer(std::move(cb), when, interval_sec);
    }

    EventLoopThread::EventLoopThread() 
        : _loop(NULL)
        , _thread(std::thread(&EventLoopThread::threadFunc, this)) {}
    EventLoopThread::~EventLoopThread() {
        //1. 退出事件循环
        _loop->quit();
        //2. 等待线程退出
        _thread.join();
    }
    //获取事件循环对象的指针
    EventLoop* EventLoopThread::startLoop() {
        // 当获取loop对象指针的时候，必须保证_loop已经赋值完毕
        std::unique_lock<std::mutex> lock(_mutex);
        _cond.wait(lock, [this](){
            return _loop != NULL; 
        });
        return _loop;
    }
    void EventLoopThread::threadFunc(){
        // 实例化了一个局部的eventloop对象
        EventLoop loop;
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _loop = &loop;
            _cond.notify_all(); //唤醒所有的阻塞等待
        }
        loop.loop(); //开始事件循环
        _loop = NULL;
    }

    EventLoopThreadPool::EventLoopThreadPool(EventLoop* baseloop)
        : _thread_num(0)
        , _next_idx(0)
        , _baseloop(baseloop){}
    EventLoopThreadPool::~EventLoopThreadPool() {}
    void EventLoopThreadPool::setThreadNum(int count) {
        _thread_num = count;
    }
    void EventLoopThreadPool::start() {
        _baseloop->assertInLoopThread();
        // 根据数量设置，创建指定数量的Loopthread
        // 根据创建的Loopthread，初始化添加loop和thread成员
        for (int i = 0; i < _thread_num; i++) {
            EventLoopThread* loopThread = new EventLoopThread();
            _threads.push_back(std::unique_ptr<EventLoopThread>(loopThread));
            _loops.push_back(loopThread->startLoop());
        }
    }
    EventLoop* EventLoopThreadPool::getNextLoop() {
        _baseloop->assertInLoopThread();
        // RR轮转负载均衡策略
        if (_thread_num == 0) {
            return _baseloop;
        }
        EventLoop* retval = _loops[_next_idx];
        _next_idx++;
        if (_next_idx == _loops.size()) {
            _next_idx = 0;
        }
        return retval;
    }
}