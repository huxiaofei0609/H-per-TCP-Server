#pragma once
#include <sys/epoll.h>
#include <vector>
#include <map>
#include "timestamp.h"

namespace net {
class Channel;
class EventLoop;
class Timestamp;
class Poller {
    public:
        typedef std::vector<Channel*> ChannelList;
        Poller(EventLoop* loop) : _ownerLoop(loop) {}
        virtual ~Poller() = default;
        // 获取就绪channel数组
        virtual Timestamp poll(int timeoutMs, ChannelList* activeChannels) = 0;
        // 新增或修改或移除channel的事件监控
        virtual void updateChannel(Channel* channel) = 0;
        // 移除channel的事件监控以及channel管理
        virtual void removeChannel(Channel* channel) = 0;
        // 判断channel是否在管理中
        virtual bool hasChannel(Channel* channel) const;
        // 创建默认的Poller对象
        static Poller* newDefaultPoller(EventLoop* loop);
    protected:
        typedef std::map<int, Channel*> ChannelMap;
        ChannelMap _channels;
    private:
        EventLoop* _ownerLoop;
};
namespace { // Channel的监控状态
    const int kNew = -1;   //channel是新建的
    const int kAdded = 1;  //channel已添加监控
    const int kDeleted = 2;//channel被移除了监控
}
namespace {
    static const int kNoneEvent = 0;
    static const int kReadEvent = EPOLLIN | EPOLLPRI;
    static const int kWriteEvent = EPOLLOUT;
}
class EPollPoller : public Poller{
    public:
        EPollPoller(EventLoop* loop);
        ~EPollPoller() override;
        // 获取就绪channel列表，比较特殊的是这里用了动态数组，如果满载就扩容
        Timestamp poll(int timeoutMs, ChannelList* activeChannels) override;
        // 如果channel状态是 kNew || kDeleted 就添加监控，如果是kNew 还要添加管理
        //     添加完毕后，将channel状态设置为 kAdded 
        // 如果是 kAdded 还更新，监控事件是0就移除监控，并置位kDeleted，否则就是更新事件
        void updateChannel(Channel* channel) override;
        // 从管理中移除channel，并移除channel的事件监控，置位channel状态为kNew
        void removeChannel(Channel* channel) override;
    private:
        // 从EventList中获取就绪事件的channel，设置就绪事件，加入activeChannels中
        void fillActiveChannels(int numEvents, ChannelList* activeChannels) const;
        // 实际的epoll操作接口
        void update(int operation, Channel* channel);
    private:
        static const int kInitEventListSize = 16;
        typedef std::vector<struct epoll_event> EventList;
        int _epollfd;
        EventList _events;
};

}