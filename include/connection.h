#pragma once
#include "channel.h"
#include "details.h"
#include "socket.h"
#include "buffer.h"
#include <any>
#include <cassert>

namespace net {
    class TcpConnection;
    using TcpConnectionPtr = std::shared_ptr<TcpConnection>;
    using ConnectionCallback = std::function<void(TcpConnectionPtr)>;
    using MessageCallback = std::function<void(TcpConnectionPtr, Buffer*, Timestamp)>;
    using CloseCallback = std::function<void(TcpConnectionPtr)>;
    class TcpConnection : public std::enable_shared_from_this<TcpConnection> {
            enum State { kDisconnected, kConnecting, kConnected, kDisconnecting };
        public:
            // 初始化成员；设置channel回调；设置连接保活
            TcpConnection(EventLoop *loop, int fd, int id)
                : _id(id)
                , _state(kConnecting)
                , _loop(loop)
                , _socket(new Socket(fd))
                , _channel(new Channel(loop, fd)) {
                // 设置套接字选项：连接保活
                _socket->setKeepAlive(true);
                // 设置channel回调
                _channel->setReadCallback(std::bind(&TcpConnection::handleRead, this, std::placeholders::_1));
                _channel->setWriteCallback(std::bind(&TcpConnection::handleWrite, this));
                _channel->setCloseCallback(std::bind(&TcpConnection::handleClose, this));
                _channel->setErrorCallback(std::bind(&TcpConnection::handleError, this));
                // LOG_DEBUG("construct TcpConnection at : %p - %d", this, _socket->fd());
            }
            // 没有什么要做的
            ~TcpConnection() {
                // LOG_DEBUG("desstruct TcpConnection at : %p - %d", this, _socket->fd());
                assert(_state == kDisconnected);
            }
            //成员操作
            int id() { return _id; }
            bool connected() { return _state == kConnected; }
            bool disconnected() { return _state == kDisconnected; }
            EventLoop* loop() { return _loop; }
            Buffer* inputBuffer() { return &_inputBuffer; }
            Buffer* outputBuffer() { return &_outputBuffer; }
            void setContext(std::any context) { _context = std::move(context); }
            const std::any& context() const { return _context; }
            std::any& mutableContext() { return _context; }
            void setConnectionCallback(ConnectionCallback cb) { _onConnection = std::move(cb); }
            void setMessageCallback(MessageCallback cb) { _onMessage = std::move(cb); }
            void setCloseCallback(CloseCallback cb) { _onClose = std::move(cb); }

            void send(const void *data, size_t len);
            void forceClose();
            void connectEstablished();
            void connectDestroyed();
        private:
            void sendInLoop(const void *data, size_t len);
            void sendInLoop(const std::string &str);
            void forceCloseInLoop();
            void handleRead(Timestamp recvTime);
            void handleWrite();
            void handleClose();
            void handleError();
        private:
            const int64_t _id;  // 标识ID
            State _state; // 连接状态
            EventLoop *_loop;
            std::unique_ptr<Socket> _socket; //描述符对应的套接字对象
            std::unique_ptr<Channel> _channel; //描述符事件处理对象
            Buffer _inputBuffer;  // 输入缓冲区
            Buffer _outputBuffer; // 输出缓冲区
            std::any _context;    // 上下文对象
            ConnectionCallback _onConnection;
            MessageCallback _onMessage;
            CloseCallback _onClose;
    };
}