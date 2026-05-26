#include"../include/poller.h"
#include"../include/channel.h"
#include"../include/eventloop.h"
#include"../include/timestamp.h"
#include"../include/timer.h"
#include "../include/socket.h"
#include "../include/buffer.h"
#include "../include/acceptor.h"
#include "../include/connection.h"
#include "../include/server.h"
#include <iostream>
#include <cassert>
#include <cstring>

void onConnection(net::TcpConnectionPtr conn)
{
    if(conn->connected())
    {
        if(conn->connected())
        {
            LOG_DEBUG("新连接建立");
        }
        else
        {
            LOG_DEBUG("连接关闭");
        }
    }
}
void onMessage(net::TcpConnectionPtr conn,net::Buffer* buf,net::Timestamp rtime)
{
    std::string str = buf->retrieveAllAsString();
    std::cout << str << std::endl; 
    conn->send(str.data(),str.size());
    conn->forceClose();
}
int main()
{
    net::EventLoop baseloop;
    net::TcpServer server(&baseloop,net::InetAddress(8080));
    server.setThreadNum(3);
    server.setConnectionCallback(onConnection);
    server.setMessageCallback(onMessage);
    server.start();
    baseloop.loop(); //启动主事件循环
    /*
    net::Buffer buffer;
    //添加1000条 helloworld+N \n
    uint32_t size = 0;
    for(int i=0; i< 1000; i++)
    {
        std::string str = "HelloWorld" + std::to_string(i) + "\n";
        buffer.append(str.c_str(),str.size());
        size += str.size();
    }
    buffer.prepend(&size,sizeof(size));//添加前置48数据
    uint32_t num;
    assert(buffer.readableBytes() == sizeof(size) + size);
    memcpy(&num,buffer.peek(),sizeof(num));//取出前置4字节数据
    assert(num == size);
    buffer.retrieve(sizeof(num));
    for(int i = 0;i < 1000;i++)
    {
        std::optional<std::string> line = buffer.getline();
        std::string str = "HelloWorld" + std::to_string(i) + "\n";
        assert(line);
        //std::cout << "[" << str << "]<>[" << *line << "]\n";
        assert(*line == str);
    }
    assert(buffer.readableBytes() == 0);
*/
    /*
    net::EventLoop baseloop;
    net::TimerQueue timer(&baseloop);
    net::Timestamp now = net::Timestamp::now();
    
    baseloop.runAt(net::addTime(now,2),[](){
        std::cout << "这是一个2s的定点定时任务" << std::endl;
    });
    baseloop.runAfter(4,[](){
        std::cout << "这是一个4s的延迟定时任务" << std::endl;
    });
    baseloop.runEvery(1,[](){
        //static int count = 0;
        std::cout << "这是一个1s的循环定时任务" << std::endl;
    });
    baseloop.loop();
    */
    return 0;
}
