#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>

// 全局统计变量（原子类型，无锁线程安全）
std::atomic<uint64_t> total_requests{0};   // 总请求数
std::atomic<uint64_t> total_bytes{0};      // 总收发字节数
std::atomic<bool> stop_flag{false};        // 停止标志

// 单个连接的echo测试
bool test_echo_connection(const std::string& server_ip, int server_port, 
                         const std::string& send_msg) {
    // 创建socket
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) return false;

    // 设置连接超时（5秒）
    struct timeval timeout = {5, 0};
    setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    // 连接服务器
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server_port);
    inet_pton(AF_INET, server_ip.c_str(), &server_addr.sin_addr);

    if (connect(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        close(sockfd);
        return false;
    }

    // 发送消息
    ssize_t send_len = send(sockfd, send_msg.c_str(), send_msg.size(), 0);
    if (send_len != (ssize_t)send_msg.size()) {
        close(sockfd);
        return false;
    }

    // 接收回显（必须收满和发送一样多的字节）
    char recv_buf[1024];
    ssize_t recv_len = 0;
    while (recv_len < send_len) {
        ssize_t n = recv(sockfd, recv_buf + recv_len, send_len - recv_len, 0);
        if (n <= 0) {
            close(sockfd);
            return false;
        }
        recv_len += n;
    }

    // 验证回显内容是否正确
    if (memcmp(recv_buf, send_msg.c_str(), send_len) != 0) {
        close(sockfd);
        return false;
    }

    // 更新统计
    total_requests++;
    total_bytes += send_len * 2;  // 收发各算一次字节数

    close(sockfd);
    return true;
}

// 工作线程函数
void worker_thread(const std::string& server_ip, int server_port, 
                  const std::string& send_msg) {
    while (!stop_flag) {
        test_echo_connection(server_ip, server_port, send_msg);
    }
}

int main(int argc, char* argv[]) {
    if (argc != 6) {
        std::cout << "用法: " << argv[0] 
                  << " <服务器IP> <端口> <并发线程数> <消息长度(字节)> <压测时间(秒)>" 
                  << std::endl;
        std::cout << "示例: " << argv[0] << " 127.0.0.1 8080 4 64 10" << std::endl;
        return 1;
    }

    // 解析命令行参数
    std::string server_ip = argv[1];
    int server_port = atoi(argv[2]);
    int thread_num = atoi(argv[3]);
    int msg_len = atoi(argv[4]);
    int test_time = atoi(argv[5]);

    // 生成测试消息（固定长度的随机字符串）
    std::string send_msg(msg_len, 'a');
    for (int i = 0; i < msg_len; i++) {
        send_msg[i] = 'a' + (i % 26);
    }

    std::cout << "=== TCP Echo 压测开始 ===" << std::endl;
    std::cout << "服务器: " << server_ip << ":" << server_port << std::endl;
    std::cout << "并发线程数: " << thread_num << std::endl;
    std::cout << "消息长度: " << msg_len << " 字节" << std::endl;
    std::cout << "压测时间: " << test_time << " 秒" << std::endl << std::endl;

    // 启动所有工作线程
    std::vector<std::thread> threads;
    auto start_time = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < thread_num; i++) {
        threads.emplace_back(worker_thread, server_ip, server_port, send_msg);
    }

    // 等待压测时间结束
    std::this_thread::sleep_for(std::chrono::seconds(test_time));
    stop_flag = true;

    // 等待所有线程退出
    for (auto& t : threads) {
        t.join();
    }

    // 计算结果
    auto end_time = std::chrono::high_resolution_clock::now();
    double duration = std::chrono::duration<double>(end_time - start_time).count();
    double qps = total_requests.load() / duration;
    double throughput_mb = (total_bytes.load() / 1024.0 / 1024.0) / duration;

    // 输出结果
    std::cout << "=== 压测结果 ===" << std::endl;
    std::cout << "总运行时间: " << duration << " 秒" << std::endl;
    std::cout << "总成功请求数: " << total_requests.load() << std::endl;
    std::cout << "总收发字节数: " << total_bytes.load() << " 字节" << std::endl;
    std::cout << "平均QPS: " << (uint64_t)qps << " req/s" << std::endl;
    std::cout << "平均吞吐量: " << throughput_mb << " MB/s" << std::endl;

    return 0;
}