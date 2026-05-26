#include"timestamp.h"
#include<sys/time.h>
#include<cstdio>
#include<string>
#include<cstdint>
#include<ctime>

namespace net
{
        Timestamp::Timestamp() 
        : _microSecondsSinceEpoch1(0)
        {}
        Timestamp::Timestamp(int64_t usec) 
        : _microSecondsSinceEpoch1(usec)
        {}
        //1.判断时间戳是否有效,0就是无效的
        bool Timestamp::valid()
        {
            return _microSecondsSinceEpoch1 > 0;
        }
        //2.获取时间戳对应的格式化字符串 yyyy-mm-dd hh:mm:ss
        std::string Timestamp::toFormatString()
        {
            //gtime_r
            //将微秒单位的时间戳转换为秒的时间戳
            time_t t = _microSecondsSinceEpoch1 / microSecondsPerSecond;
            //将时间戳转换为struct tm结构
            struct tm lt;
            localtime_r(&t, &lt);
            //组织字符串
            char buf[32];
            snprintf(buf,31,"%d-%d-%d %d:%d:%d",lt.tm_year + 1900,lt.tm_mon + 1,
                lt.tm_mday,lt.tm_hour,lt.tm_min,lt.tm_sec);
                return buf;
        }
        //3.将unix中单位是秒的时间戳转换为微妙的时间戳
        void Timestamp::fromUnixTime(time_t t)
        {
            return fromUnixTime(t,0);
        }
        void Timestamp::fromUnixTime(time_t t,int usec)
        {
            _microSecondsSinceEpoch1 = t*microSecondsPerSecond + usec;
        }
        //返回时间戳的值(微妙)
        int64_t Timestamp::microSecondsSinceEpoch() const
        {
            return _microSecondsSinceEpoch1;
        }
       //返回时间戳的值(妙)
        time_t Timestamp::secondsSinceEpoch() const
        {
            return _microSecondsSinceEpoch1 / microSecondsPerSecond;
        }
        //4.静态函数:获取系统当前时间对应的时间戳对象
        Timestamp Timestamp::now()
        {
            struct timeval tv;
            gettimeofday(&tv,NULL);
            return Timestamp(tv.tv_sec*microSecondsPerSecond + tv.tv_usec);
        }
        Timestamp Timestamp::invalid()
        {
            return Timestamp();
        }
        

}