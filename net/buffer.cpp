#include "buffer.h"
#include <cassert>
#include <cstring>
#include <sys/uio.h>
#include <iostream>
#include <string>

namespace net {
    Buffer::Buffer()
        : _buffer(kInitialSize)
        , _reader_idx(kCheapPrepend)
        , _writer_idx(kCheapPrepend) {}
    Buffer::Buffer(const Buffer&other)
        : _buffer(other._buffer)
        , _reader_idx(other._reader_idx)
        , _writer_idx(other._writer_idx) {}
    Buffer::Buffer(Buffer&&other) {
        Buffer tmp;
        tmp.swap(other);
        tmp.swap(*this);
    }
    Buffer& Buffer::operator=(const Buffer&other) {
        Buffer tmp(other);
        tmp.swap(*this);
        return *this;
    }
    Buffer& Buffer::operator=(Buffer&&other) {
        Buffer tmp(std::move(other));
        tmp.swap(*this);
        return *this;
    }
    void Buffer::swap(Buffer&other) {
        _buffer.swap(other._buffer);
        std::swap(_reader_idx, other._reader_idx);
        std::swap(_writer_idx, other._writer_idx);
    }
    // 获取可读起始地址
    const char* Buffer::peek() const {
        return begin() + _reader_idx;
    }
    // 获取可读数据大小
    size_t Buffer::readableBytes() const  {
        return _writer_idx - _reader_idx;
    }
    // 获取当前可写空间大小
    size_t Buffer::writableBytes() const {
        return _buffer.size() - _writer_idx;
    }
    // 将读指针向后偏移指定长度
    void Buffer::retrieve(size_t len) {
        assert(len <= readableBytes());
        _reader_idx += len;
    }
    void Buffer::retrieveAll() {
        retrieve(readableBytes());
    }
    // 获取所有的数据通过string返回，并偏移读指针
    std::string Buffer::retrieveAllAsString() {
        return retrieveAsString(readableBytes());
    }
    std::string Buffer::retrieveAsString(size_t len) {
        assert(len <= readableBytes());
        std::string retval;
        //获取数据到string中
        retval.assign(peek(), len);
        //偏移读指针
        retrieve(len);
        return retval;
    }
    // 可读数据末尾追加新数据
    void Buffer::append(const void* data, size_t len)  {
        //1. 确保空闲空间足够（不够就需要扩容）
        ensureWritableBytes(len);
        //2. 将数据拷贝到缓冲区中
        std::copy((const char*)data, (const char*)data + len, beginWrite());
        //3. 将写指针向后偏移
        hasWritten(len);
        // std::cout << "[" << std::string((const char*)data, len) << "]\n";
    }
    // 确保当前可写空间足够大：够了就返回，不够就扩容
    void Buffer::ensureWritableBytes(size_t len) {
        // 检查后置空闲空间是否足够，足够则返回，不够则扩容
        if (len <= writableBytes()) {
            return;
        }else {
            makeSpace(len);
        }
    }
    // 获取写入起始位置
    char* Buffer::beginWrite() {
        return begin() + _writer_idx;
    }
    // 将写指针向后偏移
    void Buffer::hasWritten(size_t len) {
        assert(len <= writableBytes());
        _writer_idx += len;
    }
    //获取空间起始地址
    const char* Buffer::begin() const{
        return &_buffer[0];
    } 
    char* Buffer::begin(){
        return &_buffer[0];
    } 
    size_t Buffer::prependableBytes() {
        return _reader_idx;
    }
    void Buffer::makeSpace(size_t len) {
        // 1. 前置空闲空间大小+后置空闲空间大小 < len + kCheapPrepend
        //   这种情况简单处理：向后扩容
        // 2. 前置空闲空间大小+后置空闲空间大小 >= len + kCheapPrepend
        //   这种情况，将当前已有的数据，向前拷贝到起始位置，将空闲空间全部放在后边作为连续空间
        if (prependableBytes() + writableBytes() < len + kCheapPrepend) {
            _buffer.resize(_writer_idx + len);
        }else {
            assert(kCheapPrepend < _reader_idx);
            // 1. 获取可读数据大小
            size_t dataSize = readableBytes();
            // 2. 将数据拷贝到起始位置（前置还是有一个固定的预留空间）
            std::copy(begin() + _reader_idx, 
                      begin() + _writer_idx,
                      begin() + kCheapPrepend);
            // 3. 重置读写指针位置
            _reader_idx = kCheapPrepend;
            _writer_idx = _reader_idx + dataSize;
            assert(dataSize == readableBytes());
        }
    }
    void Buffer::prepend(const void *data, size_t len) {
        assert(len <= prependableBytes());
        // 将读指针向前偏移len字节
        _reader_idx -= len;
        // 拷贝数据到读指针指向位置
        std::copy((const char*)data,  //要拷贝的目标数据的起始地址
                  (const char*)data + len,  // 要拷贝的目标数据的结束地址
                  begin() + _reader_idx);
    }
    std::optional<std::string> Buffer::getline() {
        // memchr 从可读数据中查找\n
        void* pos = memchr((void*)peek(), '\n', readableBytes()); // strchr
        if (pos == NULL) {
            return std::nullopt;
        }
        // 构造string对象，拷贝数据进去
        size_t lineSize = (char*)pos - peek() + 1;
        // std::string str(peek(), lineSize);
        // std::cout << "获取数据: [" << str << "]\n";
        return retrieveAsString(lineSize);
    }
    
    // 从描述符中读取数据到缓冲区中
    // 缓冲区剩余空间大小是固定的，但是fd能读到的数据是不定，要用到分块读取
    ssize_t Buffer::readFd(int fd, int *savedErrno) {
        //数据读取采用分块数据读取 （大块数据读取，在一次IO中取出所有可读数据）
        //ssize_t readv(int fd, const struct iovec *iov, int iovcnt);
        //ssize_t read (int fd, void* buf              , size_t count);
        size_t wableSize = writableBytes();
        char temp[65536]; // 64k
        struct iovec vec[2];
        vec[0].iov_base = beginWrite(); // 读取的数据优先写入的位置
        vec[0].iov_len = wableSize;//该位置最大写入的数据长度
        vec[1].iov_base = temp; //第二个备用空间
        vec[1].iov_len = 65536;
        // 1. 判断是否需要使用备用空间
        int count = wableSize >= 65536 ? 1 : 2;
        ssize_t ret = readv(fd, vec, count);
        // 返回值是实际读取到的数据量，判断是否实际读取的数据大小小于writableBytes()
        //  ret <= writableBytes() 代表第二块备用空间没用上，偏移写指针即可
        //  ret > writableBytes(),代表备用空间中必然有一部分数据：ret - writableBytes()
        //      这种情况就需要将备用空间的数据追加到缓冲区中
        if (ret < 0) {
            *savedErrno = errno;
        }else if (ret <= wableSize) {
            hasWritten(ret); //将写指针向后偏移
        }else {
            hasWritten(wableSize); //将写指针直接偏移到末尾
            append(temp, ret - wableSize);
        }
        return ret;
    }
}