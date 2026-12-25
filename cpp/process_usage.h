#pragma once
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QThread>
#include <algorithm>
#include <optional>
#if defined(Q_OS_WIN)
# include <qt_windows.h>
# include <psapi.h>
#else
# include <sys/resource.h>
# if defined(Q_OS_MACOS)
#  include <mach/mach.h>
# elif defined(Q_OS_LINUX)
#  include <unistd.h>
# endif
#endif

// Only the desktop process. Do not query the system-wide CPU load, peak RSS,
// unrelated processes or the virtual camera client.
namespace ProcessUsage {
using Counter = std::optional<qint64>;

inline Counter cpuMicroseconds(){
#ifdef Q_OS_WIN
    FILETIME created{},exited{},kernel{},user{};
    if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return {};
    auto ticks=[](FILETIME t){return (quint64(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
    return qint64((ticks(kernel)+ticks(user))/10);
#else
    struct rusage usage{};
    if(getrusage(RUSAGE_SELF,&usage)!=0)return {};
    auto micros=[](timeval t){return qint64(t.tv_sec)*1000000+t.tv_usec;};
    return micros(usage.ru_utime)+micros(usage.ru_stime);
#endif
}

inline Counter residentBytes(){
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb=sizeof(counters);
    if(GetProcessMemoryInfo(GetCurrentProcess(),&counters,sizeof(counters)))
        return qint64(counters.WorkingSetSize);
#elif defined(Q_OS_MACOS)
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t count=MACH_TASK_BASIC_INFO_COUNT;
    if(task_info(mach_task_self(),MACH_TASK_BASIC_INFO,reinterpret_cast<task_info_t>(&info),&count)==KERN_SUCCESS)
        return qint64(info.resident_size);
#elif defined(Q_OS_LINUX)
    QFile file(QStringLiteral("/proc/self/statm"));
    if(file.open(QIODevice::ReadOnly)){
        bool valid=false;
        const auto pages=file.readLine(256).simplified().split(' ').value(1).toLongLong(&valid);
        const auto bytes=sysconf(_SC_PAGESIZE);
        if(valid && pages>=0 && bytes>0)return pages*bytes;
    }
#endif
    return {};
}

class Sample {
    Counter previous;
    qint64 last=0;
public:
    // The total process time includes worker threads. Normalize to the
    // logical CPUs available to the process and use the actual wall interval.
    std::optional<double> update(Counter cpu,qint64 wallUs,int processors){
        const auto start=previous;
        const auto interval=wallUs-last;
        previous=cpu;last=wallUs;
        if(!cpu || !start || *cpu<*start || interval<=0 || processors<1)return {};
        return std::clamp(100.0*(*cpu-*start)/interval/processors,0.0,100.0);
    }
};
}
