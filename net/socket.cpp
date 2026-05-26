#include "socket.h"
#include "details.h"
#include <sys/uio.h>
#include <linux/tcp.h>
#include <cstring>

namespace net {
    // 创建非阻塞套接字，失败则抛异常
    int sockets::createNonblockSocket() {
        int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, IPPROTO_TCP);
        if (fd < 0) {
            LOG_FATAL("创建套接字失败");
        } 
        return fd;
    }

    // 创建普通默认套接字，失败则抛异常
    int sockets::createBlockSocket() {
        int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, IPPROTO_TCP);
        if (fd < 0) {
            LOG_FATAL("创建套接字失败");
        } 
        return fd;
    }
    // 为套接字绑定地址，失败则抛异常
    void sockets::bind(int sockfd, const struct sockaddr* addr) {
        int ret = ::bind(sockfd, addr, sizeof(struct sockaddr_in));
        if (ret < 0) {
            LOG_FATAL("套接字绑定地址失败");
        }
    }
    // 直接返回系统调用即可，失败由外部处理
    int sockets::connect(int sockfd, const struct sockaddr* addr) {
        int ret = ::connect(sockfd, addr, sizeof(struct sockaddr_in));
        if (ret < 0) {
            LOG_ERROR("连接服务器失败");
        }
        return ret;
    }
    // 开始监听套接字，失败抛异常
    void sockets::listen(int sockfd) {
        int ret = ::listen(sockfd, LISTEN_COUNT);
        if (ret < 0) {
            LOG_FATAL("监听失败");
        }
    }
    // 获取新连接，accept4可以获取的同时设置套接字选项
    // 错误情况： 可接受：EAGAIN，ECONNABORTED，EINTR，EPROTO，EPERM，EMFILE
    //不可接收抛异常：EBADF，EFAULT，EINVAL，ENFILE，ENOBUFS，ENOMEM，ENOTSOCK，EOPNOTSUPP
    int sockets::accept(int sockfd, struct sockaddr_in* addr) {
        socklen_t len = sizeof(struct sockaddr_in);
        int ret = ::accept4(sockfd, (struct sockaddr*)addr, &len, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (ret < 0) {
            switch(errno) {
                case EAGAIN: //非阻塞场景下，没有新连接
                case ECONNABORTED: //新连接异常
                case EINTR: //当前的阻塞操作被信号中断了
                case EPROTO: //协议错误
                case EPERM: // 防火墙拦截
                case EMFILE: // 文件描述符到达进程的限制上限
                    break;
                case EBADF:  //坏的文件描述符
                case EFAULT: //地址参数无效
                case EINVAL: //参数无效
                case ENFILE: //系统描述符数量达到上限
                case ENOBUFS: //内存不足
                case ENOTSOCK: //描述符不是一个套接字描述符
                case EOPNOTSUPP: //操作错误，描述符不是一个流式套接字
                    LOG_FATAL("获取新连接失败");
                default:
                    LOG_FATAL("获取新连接失败");
            }
        }
        return ret;
    }
    // 直接返回系统调用
    ssize_t sockets::read(int fd, void* buf, size_t size) {
        return ::read(fd, buf, size);  // 等价于recv(fd, buf, size, 0)
    }
    // 直接返回系统调用
    ssize_t sockets::readv(int fd, struct iovec* vec, int count) {
        // 实现分块接收，将接收到的数据，放到不连续的内存空间中
        return ::readv(fd, vec, count);
    }
    // 直接返回系统调用
    ssize_t sockets::write(int fd, const void* buf, size_t size) {
        return ::write(fd, buf, size); // 等价于send(fd, buf, size, 0)
    }
    
    // 直接返回系统调用
    void sockets::close(int fd) {
        if (fd > 0) {
            ::close(fd);
        }
    }
    // 转换为：192.168.1.1:8080 inet_ntop
    void sockets::toIpPort(char* buf, size_t size, const struct sockaddr_in* addr) {
        // 转换IP地址：inet_ntop；  转换端口：ntohs,sprintf
        memset(buf, 0x00, size);
        inet_ntop(AF_INET, &addr->sin_addr, buf, size);
        snprintf(buf + strlen(buf), size - strlen(buf), ":%u", ntohs(addr->sin_port));
    }
    // 转为网络字节序地址结构数据 inet_pton
    void sockets::fromIpPort(const char* ip, uint16_t port, struct sockaddr_in* addr) {
        inet_pton(AF_INET, ip, &addr->sin_addr);
        addr->sin_port = htons(port);
    }

    // 初始化数据，INADDR_LOOPBACK / INADDR_ANY
    InetAddress::InetAddress(uint16_t port) {
        _addr.sin_family = AF_INET;
        _addr.sin_addr.s_addr = INADDR_ANY;
        _addr.sin_port = htons(port);
    }
    // 初始化数据
    InetAddress::InetAddress(const std::string ip, uint16_t port) {
        _addr.sin_family = AF_INET;
        sockets::fromIpPort(ip.c_str(), port, &_addr);
    }
    // 地址转字符串
    std::string InetAddress::toIpPort() const {
        char buf[64] = {0};
        sockets::toIpPort(buf, 64, &_addr);
        return buf;
    }
    // 获取地址数据
    const struct sockaddr* InetAddress::getSockAddr() const {
        return (struct sockaddr*)&_addr;
    }
    // 设置地址数据
    void InetAddress::setSockAddr(struct sockaddr_in addr) {
        _addr = addr;
    }

    void Socket::bind(const InetAddress& localaddr) {
        return sockets::bind(_sockfd, localaddr.getSockAddr());
    }
    void Socket::listen() {
        return sockets::listen(_sockfd);
    }
    int Socket::accept(InetAddress* peeraddr) {
        struct sockaddr_in addr;
        int fd = sockets::accept(_sockfd, &addr);
        peeraddr->setSockAddr(addr);
        return fd;
    }
    // IPPROTO_TCP， TCP_NODELAY
    void Socket::setTcpNoDelay(bool on) {
        // int setsockopt(int sockfd, int level, int optname, const void* optval, size_t size);
        int opt = on ? 1 : 0;
        setsockopt(_sockfd, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt));
    }
    // SOL_SOCKET， SO_REUSEADDR
    void Socket::setReuseAddr(bool on) {
        int opt = on ? 1 : 0;
        setsockopt(_sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    }
    // SOL_SOCKET， SO_REUSEPORT
    void Socket::setReusePort(bool on) {
        int opt = on ? 1 : 0;
        setsockopt(_sockfd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt));
    }
    // SOL_SOCKET， SO_KEEPALIVE
    void Socket::setKeepAlive(bool on) {
        int opt = on ? 1 : 0;
        setsockopt(_sockfd, SOL_SOCKET, SO_KEEPALIVE, &opt, sizeof(opt));
    }
}