#pragma once
#include <memory>
#include <functional>
#include <sys/epoll.h>
#include "poller.h"

namespace net
{
    typedef std::function<void()> EventCallback;
    typedef std::function<void(Timestamp)> ReadEventCallback;

    class Channel
    {
    private:
        EventLoop *_loop; // 当前channel所在的线程事件循环
        int _fd;          // 要监控的描述符
        int _events;      // 要监控的事件
        int _revents;     // 实际就绪事件
        int _index;       // 状态描述:当前channel对应的描述符是否在poller中添加了监控 epol1_ctl
        // 观察者模式的另类使用
        bool _tied;
        std::weak_ptr<void> _tie;        // 指向外部管理对象 Acceptor / Connection/ TimerQueue
        bool _eventHandling;             // 描述当前处理状态:是否处于事件处理中
        bool _addedToLoop;               // 状态描述:描述当前channel是否在poller的管理中
        ReadEventCallback _readCallback; // 读事件处理回调
        EventCallback _writeCallback;    // 写事件回调
        EventCallback _closeCallback;    // 关闭事件回调
        EventCallback _errorCallback;    // 错误事件回调
    public:
        Channel(EventLoop *loop, int fd);
        ~Channel();
        // 设置事件回调处理函数
        void setReadCallback(ReadEventCallback cb) { _readCallback = std::move(cb); }
        void setWriteCallback(EventCallback cb) { _writeCallback = std::move(cb); }
        void setCloseCallback(EventCallback cb) { _closeCallback = std::move(cb); }
        void setErrorCallback(EventCallback cb) { _errorCallback = std::move(cb); }
        // 启动当前channel中描述符的读事件爱你监控
        void enableReading()
        {
            _events |= kReadEvent; // 修改当前要监控的事件
            update();              // poller->updatechannel(this); epoll_ctl(ADD, fd, events);
        }
        void disableReading()
        {
            _events &= ~kReadEvent; // 将kReadEvent位置0，其他位不变
            update();
        }
        void enableWriting()
        {
            _events |= kWriteEvent;
            update();
        }
        void disableWriting()
        {
            _events &= ~kWriteEvent;
            update();
        }
        void disableAll()
        {
            _events = kNoneEvent;
            ;
            update();
        }
        bool isWriting()
        {
            return _events & kWriteEvent;
        }
        bool isReading()
        {
            return _events & kReadEvent;
        }
        // 设置channel监控状态（存取器）
        int index() { return _index; } // 获取描述符
        void set_index(int idx) { _index = idx; }
        // 获取当前channel所在的事件循环
        EventLoop *ownerLoop() { return _loop; }
        // 设置channel的外部管理对象，通过_tie成员观察外部对象是否已经被释放
        void tie(const std::shared_ptr<void> &obj)
        {
            _tie = obj;
            _tied = true;
        }
        // 获取描述符
        int fd() { return _fd; }
        // 获取要监控的事件
        int events() { return _events; }
        // 设置实际就绪的事件
        void setREvents(int events) { _revents = events; }
        // 判断当前描述符是否还有监控的事件
        bool isNoneEvent() const { return _events == kNoneEvent; }
        // 移除监控&管理
        // 总体的事件处理:根据不同的实际就绪的事件，调用不同的回调函数进行事件处理
        void handleEvent(Timestamp receiveTime)
        {
            if (_tied)
            {
                // 如果设置了观察者对象，主要针对的是Connection
                if (_tie.lock())
                {
                    // 通过观察者对象观察外部对象是否被释放
                    handleEventWithGuard(receiveTime);
                }
            }
            else
                {
                    // 主要针对的是Acceptor，TimerQueue
                    handleEventWithGuard(receiveTime);
                }
            
        }
        // 移除监控和管理
        void remove();
    private:
        void update();
        void handleEventWithGuard(Timestamp receiveTime)
        {
            // 针对不同事件进行不同的处理
            // 1.若连接挂断，且没有出发可读事件:直接handleClose
            _eventHandling = true;
            if (_revents & EPOLLHUP && !(_revents & EPOLLIN))
            {
                if (_closeCallback)
                    _closeCallback();
            }
            // 2.触发了可读事件: EPOLLIN|EPOLLPRI,调用handleRead
            if (_revents & (EPOLLIN | EPOLLPRI) || _revents & EPOLLRDHUP)
            {
                if (_readCallback)
                    _readCallback(receiveTime);
            }
            // 3.触发了可写事件: EPOLLOUT 调用handleWrite
            if (_revents & EPOLLOUT)
            {
                if (_writeCallback)
                    _writeCallback();
            }
            // 4.触发了错误事件:EPOLLERR 调用handleError
            if (_revents & EPOLLERR)
            {
                if (_errorCallback)
                    _errorCallback();
            }
            _eventHandling = false;
        }
    };
}