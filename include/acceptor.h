#pragma once
#include "details.h"
#include "channel.h"
#include "eventloop.h"
#include "socket.h"

namespace net
{
    using NewConnectionCallback = std::function<void(int, InetAddress )>;
    class Channel;
    class Acceptor
    {
    private:
        EventLoop *_loop;
        Channel _acceptChannel;
        Socket _acceptSocket;
        NewConnectionCallback _newConnCallback;
        int _idleFd; // 一个描述符的占位符
    public:
        // 初始化成员，设置channel回调函数，设置套接字的选项标志
        Acceptor(EventLoop *loop, const InetAddress &addr);
        // 关闭套接字，移除套接字的事件监控
        ~Acceptor();
        void setNewConnectionCallback(NewConnectionCallback cb);
        void listen();
    private:
        void handleRead(Timestamp recvTime);
    };

}