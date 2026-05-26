#pragma once
/*
    封装实现一个用户态的套接字收发缓冲区，用于后边实现的Connection连接对象
*/
#include <vector>
#include <string>
#include <optional>

namespace net {
    class Buffer {
        public:
            Buffer();
            Buffer(const Buffer&other);
            Buffer(Buffer&&other);
            Buffer& operator=(const Buffer&other);
            Buffer& operator=(Buffer&&other);
            void swap(Buffer&other);
            // 获取可读数据起始地址
            const char*peek() const; 
            // 获取可读数据大小
            size_t readableBytes() const ;
            // 获取当前后置可写空间大小
            size_t writableBytes() const ;
            // 将读指针向后偏移指定长度
            void retrieve(size_t len);
            void retrieveAll();
            // 获取所有的数据通过string返回，并偏移读指针
            std::string retrieveAllAsString();
            std::string retrieveAsString(size_t len);
            // 可读数据末尾追加新数据
            void append(const void* data, size_t len);
            // 确保当前可写空间足够大：够了就返回，不够就扩容
            void ensureWritableBytes(size_t len);
            // 获取写入起始位置
            char* beginWrite();
            // 将写指针向后偏移
            void hasWritten(size_t len);  // buf[4096], recv(buf)
            // 从描述符中读取数据到缓冲区中
            // 缓冲区剩余空间大小是固定的，但是fd能读到的数据是不定，要用到分块读取
            ssize_t readFd(int fd, int *savedErrno);

            //追加getline && prependableBytes prepend
            size_t prependableBytes();
            void prepend(const void *data, size_t len);

            // c++17特性 optional 
            std::optional<std::string> getline();
        private:
            char *begin(); //获取空间起始地址
            const char *begin() const ;
            void makeSpace(size_t len); //扩容
        private:
            const static int kInitialSize = 1024; //默认缓冲区大小
            const static int kCheapPrepend = 8; // 前置默认预留空间大小
            // 使用vector进行空间管理
            std::vector<char> _buffer;
            size_t _reader_idx; //读位置索引  描述读取位置
            size_t _writer_idx; //写位置索引  描述写入位置
    };
}