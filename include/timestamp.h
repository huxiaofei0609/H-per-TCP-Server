#pragma once
#include <string>
#include <time.h>
#include <sys/time.h>
namespace net
{
    class Timestamp
    {
    private:
        int64_t _microSecondsSinceEpoch1; // 微妙为单位
    public:
        Timestamp();
        Timestamp(int64_t usec);
        // 1.判断时间戳是否有效,0就是无效的
        bool valid();
        // 2.获取时间戳对应的格式化字符串 yyyy-mm-dd hh:mm:ss
        std::string toFormatString();
        // 3.将unix中单位是秒的时间戳转换为微妙的时间戳
        void fromUnixTime(time_t t);
        void fromUnixTime(time_t t, int usec);
        // 返回时间戳的值(微妙)
        int64_t microSecondsSinceEpoch() const;
        // 返回时间戳的值(妙)
        time_t secondsSinceEpoch() const;
        // 4.静态函数:获取系统当前时间对应的时间戳对象
        static Timestamp now();
        // 5.静态函数：获取一个无效的时间戳对象
        static Timestamp invalid();
        static const int microSecondsPerSecond = 1000 * 1000;
    };
    // 时间戳⽐较重载
        inline bool operator<(Timestamp lhs, Timestamp rhs)
        {
            return lhs.microSecondsSinceEpoch() < rhs.microSecondsSinceEpoch();
        }
        inline bool operator==(Timestamp lhs, Timestamp rhs)
        {
            return lhs.microSecondsSinceEpoch() == rhs.microSecondsSinceEpoch();
        }
        // 得到⼀个偏移时间
        inline Timestamp addTime(Timestamp timestamp, double seconds)
        {
            int64_t detal = seconds * Timestamp::microSecondsPerSecond;
            return Timestamp(timestamp.microSecondsSinceEpoch() + detal);
        }
}