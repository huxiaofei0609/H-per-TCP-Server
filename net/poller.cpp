#include "poller.h"
#include "details.h"
#include "channel.h"
#include <cstring>
#include <errno.h>
#include <unistd.h>
#include <cassert>

namespace net {
    int createEpoll() {
        int efd = epoll_create1(EPOLL_CLOEXEC);
        if (efd < 0) {
            LOG_FATAL("创建epoll失败: %s", strerror(errno));
        }
        return efd;
    }
    bool Poller::hasChannel(Channel* channel) const {
        if (_channels.find(channel->fd()) != _channels.end()) {
            return true;
        }
        return false;
    }
    Poller* Poller::newDefaultPoller(EventLoop* loop) {
        return new EPollPoller(loop);
    }


    //初始化成员
    EPollPoller::EPollPoller(EventLoop* loop)
        : Poller(loop)
        , _epollfd(createEpoll())
        , _events(kInitEventListSize){
    }
    //关闭epoll
    EPollPoller::~EPollPoller() {
        ::close(_epollfd);
    }
    // 获取就绪channel列表，比较特殊的是这里用了动态数组，如果满载就扩容
    Timestamp EPollPoller::poll(int timeoutMs, ChannelList* activeChannels) {
        Timestamp now = Timestamp::now();
        int ret = epoll_wait(_epollfd, &_events[0], _events.size(), timeoutMs);
        if (ret < 0) {
            if (errno == EINTR) {
                LOG_DEBUG("epoll被信号中断");
                return now;
            }
            LOG_ERROR("epoll wait 错误: %s", strerror(errno));
            return now;
        }else if (ret == 0) {
            // LOG_DEBUG("epoll wait 超时");
            return now;
        }
        fillActiveChannels(ret, activeChannels);
        if (ret == _events.size()) {
            _events.resize(_events.size() * 2);
        }
        return now;
    }
    void EPollPoller::updateChannel(Channel* channel) {
        // 针对channel的index状态进行不同处理
        // kNew ，kDeleted 表示channel描述符没有被监控
        // kAdded 表示监控中
        if (channel->index() == kNew || channel->index() == kDeleted) {
            int fd = channel->fd();
            if (channel->index() == kNew) {
                assert(_channels.find(fd) == _channels.end());
                _channels[fd] = channel;
            } else {
                //当前描述符是移除监控状态
                assert(_channels.find(fd) != _channels.end());
                assert(_channels[fd] == channel);
            }
            update(EPOLL_CTL_ADD, channel);
            channel->set_index(kAdded);
        }else {
            if (channel->events() == kNoneEvent) {
                update(EPOLL_CTL_DEL, channel);
                channel->set_index(kDeleted);
            }else {
                update(EPOLL_CTL_MOD, channel);
            }
        }
    }
    void EPollPoller::update(int operation, Channel* channel) {
        int fd = channel->fd();
        int events = channel->events();
        struct epoll_event ev;
        ev.events = events;
        ev.data.ptr = channel;
        int ret = epoll_ctl(_epollfd, operation, fd, &ev);
        if (ret < 0) {
            LOG_ERROR("epoll_ctl 错误: %s", strerror(errno));
        }
    }
    void EPollPoller::removeChannel(Channel* channel) {
        // 从epoll中移除监控
        int fd = channel->fd();
        assert(_channels.find(fd) != _channels.end());
        assert(_channels[fd] == channel);
        if (channel->index() == kAdded) {
            update(EPOLL_CTL_DEL, channel);
        }
        // 从_channels中移除管理
        _channels.erase(channel->fd());
        channel->set_index(kNew);
    }
    void EPollPoller::fillActiveChannels(int numEvents, ChannelList* activeChannels) const {
        // 从成员_events中取出就绪的事件，从事件中取出channel，添加到activeChannels
        for (int i = 0; i < numEvents; ++i) {
            Channel* channel = (Channel*)_events[i].data.ptr;
            channel->setREvents(_events[i].events); //设置实际就绪的事件
            activeChannels->push_back(channel); //添加返回信息
        }
    }
    
}