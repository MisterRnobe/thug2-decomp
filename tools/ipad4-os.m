// Standalone, read-only iOS 10 profiler for jailbroken iPad 4.
// Run alongside a Barcelona diagnostic. Times are seconds since profiler start.
#import <Foundation/Foundation.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/resource.h>
extern int proc_pid_rusage(int, int, rusage_info_t *) __attribute__((weak_import));
#include <notify.h>

extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern mach_port_t IOServiceGetMatchingService(mach_port_t, CFDictionaryRef);
extern CFTypeRef IORegistryEntryCreateCFProperty(mach_port_t, CFStringRef, CFAllocatorRef, uint32_t);
extern kern_return_t IOObjectRelease(mach_port_t);

static long long value(NSDictionary *stats, NSString *key) {
    NSNumber *n = stats[key];
    return n ? n.longLongValue : -1;
}

int main(int argc, char **argv) {
    if ((argc < 2 || argc > 4) || atoi(argv[1]) <= 0) {
        fprintf(stderr, "usage: thug2-os seconds [engine-log [backboardd-pid]]\n");
        return 2;
    }
    mach_port_t gpu = IOServiceGetMatchingService(0, IOServiceMatching("SGXDriver554"));
    if (!gpu) { fprintf(stderr, "No SGXDriver554\n"); return 1; }
    mach_port_t host = mach_host_self();
    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    double seconds = 1e-9 * scale.numer / scale.denom;
    uint64_t start = mach_absolute_time();
    int token = -1;
    if (notify_register_check("com.apple.system.thermalpressurelevel", &token) != NOTIFY_STATUS_OK) token = -1;
    int board = argc == 4 ? atoi(argv[3]) : 0;
    puts("seconds gpu renderer tiler wait renderCount splits thermal user system idle nice read_ms log_bytes board_s");
    for (;;) @autoreleasepool {
        uint64_t now = mach_absolute_time();
        double elapsed = (now - start) * seconds;
        if (elapsed >= atoi(argv[1])) break;
        NSDictionary *s = (NSDictionary *)IORegistryEntryCreateCFProperty(gpu,
            CFSTR("PerformanceStatistics"), NULL, 0);
        if (!s) { fprintf(stderr, "No PerformanceStatistics\n"); return 1; }
        host_cpu_load_info_data_t cpu = {0};
        mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
        if (host_statistics(host, HOST_CPU_LOAD_INFO, (host_info_t)&cpu, &count) != KERN_SUCCESS)
            return 1;
        uint64_t pressure = 0;
        long thermal = token >= 0 && notify_get_state(token, &pressure) == NOTIFY_STATUS_OK ? (long)pressure : -1;
        struct rusage_info_v0 usage = {0};
        double boardSeconds = -1;
        if (board > 0 && proc_pid_rusage &&
            !proc_pid_rusage(board, RUSAGE_INFO_V0, (rusage_info_t *)&usage))
            boardSeconds = (usage.ri_user_time + usage.ri_system_time) * seconds;
        struct stat st;
        long long bytes = argc >= 3 && !stat(argv[2], &st) ? st.st_size : -1;
        printf("%.3f %lld %lld %lld %lld %lld %lld %ld %u %u %u %u %.3f %lld %.6f\n", elapsed,
               value(s, @"Device Utilization %"), value(s, @"Renderer Utilization %"),
               value(s, @"Tiler Utilization %"), value(s, @"hardwareWaitTime"),
               value(s, @"CommandBufferRenderCount"), value(s, @"SplitSceneCount"),
               thermal,
               cpu.cpu_ticks[CPU_STATE_USER], cpu.cpu_ticks[CPU_STATE_SYSTEM],
               cpu.cpu_ticks[CPU_STATE_IDLE], cpu.cpu_ticks[CPU_STATE_NICE],
               (mach_absolute_time() - now) * seconds * 1000, bytes, boardSeconds);
        [s release];
        fflush(stdout);
        usleep(250000);
    }
    if (token >= 0) notify_cancel(token);
    IOObjectRelease(gpu);
    mach_port_deallocate(mach_task_self(), host);
    return 0;
}
