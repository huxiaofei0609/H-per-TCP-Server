#include "../include/eventloop.h"
#include "../include/client.h"
#include <iostream>

void onConnection(net::TcpConnectionPtr conn)
{
    if (conn->connected())
    {
        LOG_DEBUG("连接关闭");
    }
    else
    {
        LOG_DEBUG("连接失败");
    }
}
void onMessage(net::TcpConnectionPtr conn, net::Buffer *buf, net::Timestamp rtime)
{
    std::string str = buf->retrieveAllAsString();
    std::cout << str << std::endl;
}
int main()
{
    net::EventLoopThread loopthread;
    {
        net::TcpClient client(loopthread.startLoop(), net::InetAddress("127.0.0.1",8080));
        client.connect();
        client.setConnectionCallback(onConnection);
        client.setMessageCallback(onMessage);
        auto connection = client.connection();
        for (int i = 0; i < 10; i++)
        {
            std::string str = "Hello World + " + std::to_string(i);
            connection->send(str.data(), str.size());
        }
        sleep(1);
    }
    sleep(1);
    return 0;
}