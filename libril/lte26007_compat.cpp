/*
 * lte26007: 联芯 vendor libreference-ril.so 运行在 Q HIDL rild/libril 上时
 * 需要的旧 vendor libril 符号兼容层。
 *
 * - get_plmn_name(): vendor libril 的 PLMN 名称查表；返回 -1 时 reference-ril
 *   会回退到 AT+COPS 获取运营商名称（见 requestOperator 日志）。
 * - trans_request_param(): vendor libril 返回的 AT 通道参数表（8 通道 x 28 字节）。
 *   reference-ril 的 at_open_ex 对每个通道读取 +20 的 TTY 路径指针，把打开的
 *   fd 写到 +16，并在 at_send_command_full 中按 +24 的线程 id 选择通道；
 *   线程不匹配时落到 channel 7（默认 AT 命令通道）。
 *   联芯 modem 的 8 通道 TTY 按 slot 分组：
 *     slot0: TTYEMS32(主),03,10,11,16,26,30,31
 *     slot1: TTYEMS35(主),17,18,23,24,25,33,34
 *   这里按 rild 进程 cmdline（-d /dev/TTYEMS35 区分 slot1）静态填好路径。
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

static constexpr size_t kChannelCount = 8;
static constexpr size_t kChannelSize = 28;
static unsigned char sLte26007TransParam[kChannelCount * kChannelSize]
        __attribute__((aligned(16)));

static const char* const kSlot0Paths[kChannelCount] = {
    "/dev/TTYEMS32", "/dev/TTYEMS03", "/dev/TTYEMS10", "/dev/TTYEMS11",
    "/dev/TTYEMS16", "/dev/TTYEMS26", "/dev/TTYEMS30", "/dev/TTYEMS31",
};
static const char* const kSlot1Paths[kChannelCount] = {
    "/dev/TTYEMS35", "/dev/TTYEMS17", "/dev/TTYEMS18", "/dev/TTYEMS23",
    "/dev/TTYEMS24", "/dev/TTYEMS25", "/dev/TTYEMS33", "/dev/TTYEMS34",
};

__attribute__((constructor))
static void lte26007InitTransParam() {
    bool slot1 = false;
    int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        char cmdline[256];
        ssize_t n = read(fd, cmdline, sizeof(cmdline) - 1);
        close(fd);
        if (n > 0) {
            cmdline[n] = '\0';
            for (ssize_t i = 0; i < n; i++) {
                if (cmdline[i] == '\0') cmdline[i] = ' ';
            }
            if (strstr(cmdline, "TTYEMS35") != nullptr) slot1 = true;
        }
    }
    const char* const* paths = slot1 ? kSlot1Paths : kSlot0Paths;
    for (size_t i = 0; i < kChannelCount; i++) {
        unsigned char* entry = sLte26007TransParam + i * kChannelSize;
        *reinterpret_cast<int32_t*>(entry + 16) = -1;      // fd; at_open_ex fills
        *reinterpret_cast<const char**>(entry + 20) = paths[i];
        *reinterpret_cast<uintptr_t*>(entry + 24) = 0;     // thread id
    }
}

extern "C" int get_plmn_name(int /* plmn */, char** /* longName */,
                             char** /* shortName */) {
    return -1;
}

extern "C" void* trans_request_param() {
    return sLte26007TransParam;
}
