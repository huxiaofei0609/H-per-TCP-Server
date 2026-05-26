#include "server.h"

namespace net {
    // 初始化成员； 设置acceptor回调函数
    TcpServer::TcpServer(EventLoop *loop, const InetAddress &addr)
        : _baseloop(loop)
        , _pool(loop)
        , _acceptor(loop, addr)
        , _next_conn_id(1) {
        _acceptor.setNewConnectionCallback(std::bind(&TcpServer::onNewConnection, this
            , std::placeholders::_1, std::placeholders::_2));
    }
    // 将当前连接管理池中的所有连接关闭释放
    TcpServer::~TcpServer() {
        _baseloop->assertInLoopThread();
        for (auto &it : _connections) {
            TcpConnectionPtr conn(it.second);
            it.second.reset();
            conn->loop()->queueInLoop(std::bind(&TcpConnection::connectDestroyed, conn));
        }
    }
    void TcpServer::setThreadNum(int count) {
        _pool.setThreadNum(count);
    }
    void TcpServer::setConnectionCallback(ConnectionCallback cb) {
        _onConnection = std::move(cb);
    }
    void TcpServer::setMessageCallback(MessageCallback cb) {
        _onMessage = std::move(cb);
    }
    //启动服务器
    void TcpServer::start() {
        // 1. 启动事件循环池
        _pool.start();
        // 2. 开始监听
        _baseloop->runInLoop(std::bind(&Acceptor::listen, &_acceptor));
    }
    void TcpServer::onNewConnection(int fd, InetAddress addr) {
        _baseloop->assertInLoopThread();
        // 新连接的处理： 
        //1. 给新连接分配一个loop事件循环； 
        EventLoop *ioLoop = _pool.getNextLoop();
        //2. 为新连接构造Connection对象； 
        auto id = _next_conn_id.fetch_add(1);
        TcpConnectionPtr conn(new TcpConnection(ioLoop, fd, id));
        conn->setConnectionCallback(_onConnection);
        conn->setMessageCallback(_onMessage);
        conn->setCloseCallback(std::bind(&TcpServer::removeConnection, this, std::placeholders::_1));
        //3. 添加conn管理
        _connections.insert(std::make_pair(id, conn));
        //4. 调用连接就绪接口
        ioLoop->runInLoop(std::bind(&TcpConnection::connectEstablished, conn));
    }
    void TcpServer::removeConnection(TcpConnectionPtr conn) {
        _baseloop->runInLoop(std::bind(&TcpServer::removeConnectionInLoop, this, conn));
    }
    void TcpServer::removeConnectionInLoop(TcpConnectionPtr conn) {
        _baseloop->assertInLoopThread();
        // 从连接管理池中移除连接管理
        _connections.erase(conn->id());
        // 执行连接销毁操作
        conn->loop()->queueInLoop(std::bind(&TcpConnection::connectDestroyed, conn));
    }
}