#include "acceptor.h"

namespace net {
    // 初始化成员，设置channel回调函数，设置套接字的选项标志
    Acceptor::Acceptor(EventLoop *loop, const InetAddress &addr)
        : _loop(loop)
        , _acceptSocket(sockets::createNonblockSocket())
        , _acceptChannel(_loop, _acceptSocket.fd())
        , _idleFd(::open("/dev/null", O_CLOEXEC | O_CREAT)) {
        // _idleFd占位符的作用：
        //   应用于accept的时候，进程描述符数量达到上限，内核里边有就绪的新连接，
        //   但是受限于进程描述符数量，无法获取出来，就会一直触发可读事件
        assert(_idleFd >= 0);
        // 设置套接字选项
        _acceptSocket.setReuseAddr(true);
        _acceptSocket.bind(addr);
        // 为channel设置事件处理回调函数
        _acceptChannel.setReadCallback(std::bind(&Acceptor::handleRead, this, std::placeholders::_1));
    }
    // 关闭描述符，移除套接字的事件监控
    Acceptor::~Acceptor() {
        ::close(_idleFd);
        _acceptChannel.disableAll();
        _acceptChannel.remove();
    }
    void Acceptor::listen() {
        _loop->assertInLoopThread();
        // 对监听套接字开始监听
        _acceptSocket.listen();
        // 对channel启动读事件监控
        _acceptChannel.enableReading();
    }
    void Acceptor::setNewConnectionCallback(NewConnectionCallback cb) {
        _newConnCallback = std::move(cb);
    }
    void Acceptor::handleRead(Timestamp recvTime) {
        _loop->assertInLoopThread();
        InetAddress addr;
        int fd = _acceptSocket.accept(&addr);
        if (fd >= 0) {
            if (_newConnCallback) 
                _newConnCallback(fd, addr);
            else 
                ::close(fd);
        }else {
            // 出错了，就绪的连接就没取出来，关闭占位符，取出新连接，重新关闭新连接，重新进行占位
            ::close(_idleFd);
            _idleFd = _acceptSocket.accept(&addr);
            ::close(_idleFd);
            _idleFd = open("/dev/null", O_CLOEXEC | O_CREAT);
        }
    }
}