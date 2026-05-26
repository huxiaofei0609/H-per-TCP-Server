#pragma once
#include "eventloop.h"
#include "connection.h"

namespace net
{
    class TcpClient
    {
        private:
        std::mutex _mutex;
        std::condition_variable _cond;
        InetAddress _srvAddr;
        EventLoop *_baseloop;
        TcpConnectionPtr _connection;
        ConnectionCallback _onConnection;
        MessageCallback _onMessage;
        public:
        //初始化成员
        TcpClient(EventLoop *loop,InetAddress addr);
        //关闭连接
        ~TcpClient();
        //连接服务端
        void connect();
        //获取通信连接对象
        TcpConnectionPtr connection();
        void setConnectionCallback(ConnectionCallback cb);
        void setMessageCallback(MessageCallback cb);
        private:    
        //连接重试接口
        void retry(int fd);
        void retryInLoop();
        //连接成功时，为描述符构造连接对象
        void newConnection(int fd);
        //连接关闭时，调用回调函数，移除连接管理
        void removeConnection(TcpConnectionPtr conn);

    };
}