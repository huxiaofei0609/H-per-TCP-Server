#pragma once
#include "eventloop.h"
#include "connection.h"
#include "acceptor.h"

namespace net
{
    class TcpServer
    {
        private:
        EventLoop* _baseloop; //主reactor
        EventLoopThreadPool _pool; //从属reactor池
        Acceptor _acceptor; //监听套接字管理对象
        std::atomic<int64_t> _next_conn_id;  //下一个连接标识
        std::unordered_map<int64_t,TcpConnectionPtr> _connections; //连接管理池
        ConnectionCallback _onConnection;
        MessageCallback _onMessage;
        public:
        //初始化成员；设置acceptor回调函数
        TcpServer(EventLoop *loop,const InetAddress &addr);
        //将当前连接管理池中的所有连接关闭释放
        ~TcpServer();
        void setThreadNum(int count);
        void setConnectionCallback(ConnectionCallback cb);
        void setMessageCallback(MessageCallback  cb);
        void start(); //启动服务器
        private:
        void onNewConnection(int fd,InetAddress addr);
        void removeConnection(TcpConnectionPtr conn);
        void removeConnectionInLoop(TcpConnectionPtr conn);
    }; 
}