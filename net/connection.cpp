#include "connection.h"
#include "eventloop.h"

namespace net {
    void TcpConnection::send(const void *data, size_t len) {
        // 若发送数据的时候就在loop线程中，则直接发送，否则则将send任务压入到loop任务池中
        if (_loop->isInLoopThread()) {
            sendInLoop(data, len);
        }else {
            std::string str((char*)data, len);
            void (TcpConnection::*fp)(const std::string&) = &TcpConnection::sendInLoop;
            _loop->runInLoop(std::bind(fp, this, str));
        }
    }
    void TcpConnection::sendInLoop(const std::string &str) {
        sendInLoop((const void*)str.c_str(), str.size());
    }
    void TcpConnection::sendInLoop(const void *data, size_t len){
        _loop->assertInLoopThread();
        // 1. 若当前没有进行描述的写事件监控，且发送缓冲区中没有数据： 
        //        则直接write/send数据；  否则将数据放入发送缓冲区中
        // 2. 若直接发送数据，数据没有发送完，就要把剩余数据放入到自己的发送缓冲区，开启写事件监控
        bool errFlag = false; //错误标志，用于保存write是否出错了
        int32_t leftSize = len; //剩余要发送的数据量
        int32_t nwrote = 0;
        if (!_channel->isWriting() && _outputBuffer.readableBytes() == 0) {
            nwrote = sockets::write(_socket->fd(), data, len);
            if (nwrote >= 0) {
                leftSize -= nwrote; //计算剩余数据量
            }else {
                LOG_ERROR("写入数据失败: %d!", _socket->fd());
                errFlag = true;
            }
        }
        if (leftSize > 0 && errFlag == false) {
            // 将剩余数据放入缓冲区
            _outputBuffer.append((const char*)data + nwrote, leftSize);
            if (!_channel->isWriting()) {
                _channel->enableWriting(); //开启写事件监控
            }
        }
    }
    void TcpConnection::forceClose() {
        // 连接不管是不是在线程中，都不能直接关闭，必须压任务到loop任务池中进行
        // 主要时为了避免任务池中有send任务
        _state = kDisconnecting; //连接状态设置为关闭中
        _loop->queueInLoop(std::bind(&TcpConnection::forceCloseInLoop, shared_from_this()));
    }
    void TcpConnection::forceCloseInLoop() {
        _loop->assertInLoopThread();
        // 设置状态为 kdisConnected, 解除事件监控，移除监控管理，调用回调函数.....
        if (_state == kConnected || _state == kDisconnecting){
            handleClose();
        }
        //kDisconnecting状态说明：这是调用forceClose的时候设置的
        //kConnected 状态说明：整个服务端释放资源的时候会调用connectionCallback - 内部可能用户调用的conn->forceClose()
    }
    void TcpConnection::connectEstablished(){
        // 连接对象所有初始化工作都完成后，才会被调用的接口，而且必须在loop线程中
        _loop->assertInLoopThread();
        assert(_state == kConnecting);
        _state = kConnected;
        // 设置channel中的观察者对象
        _channel->tie(shared_from_this());
        // 启动channel的读事件监控
        _channel->enableReading();
        // 调用连接建立回调函数
        if (_onConnection) _onConnection(shared_from_this());
    }
    
    void TcpConnection::handleClose() {
        // 这是实际的释放资源回调
        // 设置状态为kDisconnected， 解除事件监控，调用回调函数
        _loop->assertInLoopThread();
        // 这个断言保证了handleClose永远只会被调用一次
        assert(_state == kConnected || _state == kDisconnecting);
        _state = kDisconnected;
        _channel->disableAll();
        TcpConnectionPtr gardThis(shared_from_this());//额外保存一份智能指针对象，防止
        if (_onConnection) _onConnection(gardThis); //这是用户设置的连接建立/关闭回调函数
        if (_onClose) _onClose(gardThis); //这是框架内部的资源释放回调处理函数
    }
    void TcpConnection::connectDestroyed() {
        // 这个接口是整个服务器TcpServer析构的时候释放连接对象时调用的
        _loop->assertInLoopThread();
        if (_state == kConnected) { //连接建立中
            _channel->disableAll();
            if (_onConnection) _onConnection(shared_from_this());
        }
        _channel->remove(); //移除事件监控管理
    }
    void TcpConnection::handleRead(Timestamp recvTime) {
        _loop->assertInLoopThread();
        // 将socket内核缓冲区的数据读取到outputbuffer中，然后调用messageCallback
        int errNum;
        ssize_t n = _inputBuffer.readFd(_socket->fd(), &errNum);
        if (n == 0) {
            // 连接断开
            return handleClose();
        }else if (n < 0) {
            // 读取出错
            return handleError();
        }
        if (_onMessage) 
            _onMessage(shared_from_this(), &_inputBuffer, recvTime);
    }
    void TcpConnection::handleWrite() { //写事件触发的时候调用的
        _loop->assertInLoopThread();
        if (_channel->isWriting() == false) {
            //连接半关闭
            LOG_ERROR("CONNECTION FD %d is shutdown write", _socket->fd());
            return ;
        }
        ssize_t n = sockets::write(_socket->fd(), _outputBuffer.peek(), _outputBuffer.readableBytes());
        if (n <= 0) {
            LOG_ERROR("发送数据出错");
            return ;
        }
        _outputBuffer.retrieve(n); //将发送缓冲区的读指针向后偏移
        // 需要考虑发送缓冲区中的数据有没有发送完毕，发送缓冲区没有数据了，关闭写事件监控
        if (_outputBuffer.readableBytes() == 0) {
            _channel->disableWriting();
        }
    }
    void TcpConnection::handleError() {
        _loop->assertInLoopThread();
        LOG_ERROR("连接操作出错");
    }
}