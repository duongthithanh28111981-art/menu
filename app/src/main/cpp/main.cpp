#include <jni.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/uio.h>
#include <sys/types.h>
#include <signal.h>
#include <time.h>
#include <atomic>
#include <android/log.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ThangDepZai", __VA_ARGS__)
#define PI 3.14159265358979323846f

struct Vec3 {
    float x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(float _x, float _y, float _z) : x(_x), y(_y), z(_z) {}
    Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    float Distance(const Vec3& o) const {
        return sqrtf((x - o.x) * (x - o.x) + (y - o.y) * (y - o.y) + (z - o.z) * (z - o.z));
    }
};

namespace Offsets {
    const uintptr_t CurrentMatch = 0x90;
    const uintptr_t LocalPlayer = 0x680;
    const uintptr_t DictionaryEntities = 0x128;
    const uintptr_t Player_IsDead = 0x25F8;
    const uintptr_t Player_ShadowBase = 0x58;
    const uintptr_t MainCameraTransform = 0x460;
    const uintptr_t AimRotation = 0x1C9C;
    const uintptr_t Bone_Head = 0x08;
    const uintptr_t Bone_Neck = 0x06;
}

struct EspPlayer {
    Vec3 head;
    Vec3 body;
    float dist;
};

static std::atomic<bool> g_aimBot(false);
static std::atomic<bool> g_esp(false);
static std::atomic<float> g_fov(120.0f);
static std::atomic<float> g_smooth(0.45f);
static std::atomic<float> g_espMaxDist(300.0f);
static std::atomic<bool> g_antiBan(true);
static std::atomic<bool> g_bypass(true);
static std::atomic<bool> g_hideModule(true);
static std::atomic<bool> g_autoExit(true);
static std::atomic<bool> g_strongBypass(true);
static std::atomic<bool> g_antiScan(true);
static std::atomic<bool> g_detected(false);
static std::atomic<bool> g_bypassActive(false);
static std::atomic<uint64_t> g_matchEndTime(0);
static std::atomic<bool> g_matchEnded(false);
static std::atomic<bool> g_running(false);

static pid_t g_gamePid = -1;
static uintptr_t g_libil2cppBase = 0;
static pthread_t g_thread;
static bool g_threadCreated = false;

static EspPlayer g_espList[64];
static std::atomic<int> g_espCount(0);
static Vec3 g_camPos;

static inline uint64_t NowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000ULL;
}

static inline bool FileExists(const char* path) {
    return access(path, F_OK) == 0;
}

static bool DetectFrida() {
    if (FileExists("/data/local/tmp/frida-server")) return true;
    if (FileExists("/data/local/tmp/re.frida.server")) return true;
    if (FileExists("/data/local/tmp/frida")) return true;
    FILE* f = fopen("/proc/net/tcp", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            if (strstr(line, "69BE")) {
                fclose(f);
                return true;
            }
        }
        fclose(f);
    }
    return false;
}

static bool DetectDebugger() {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/status", getpid());
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool traced = false;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "TracerPid:")) {
            int pid = atoi(line + 10);
            if (pid != 0) traced = true;
            break;
        }
    }
    fclose(f);
    return traced;
}

static bool DetectEmulator() {
    if (FileExists("/dev/qemu_pipe")) return true;
    if (FileExists("/dev/socket/qemud")) return true;
    if (FileExists("/system/lib/libc_malloc_debug_qemu.so")) return true;
    if (FileExists("/sys/qemu_trace")) return true;
    if (FileExists("/system/bin/qemu-props")) return true;
    if (FileExists("/dev/goldfish_pipe")) return true;
    return false;
}

static bool DetectRootArtifacts() {
    if (FileExists("/system/app/Superuser.apk")) return true;
    if (FileExists("/sbin/su")) return true;
    if (FileExists("/system/bin/su")) return true;
    if (FileExists("/system/xbin/su")) return true;
    if (FileExists("/data/local/xbin/su")) return true;
    if (FileExists("/data/local/bin/su")) return true;
    if (FileExists("/system/sd/xbin/su")) return true;
    if (FileExists("/system/bin/failsafe/su")) return true;
    if (FileExists("/data/local/su")) return true;
    if (FileExists("/su/bin/su")) return true;
    if (FileExists("/magisk")) return true;
    return false;
}

static void CleanSuspiciousLogs() {
    const char* files[] = {
        "/sdcard/thangdepzai.log",
        "/sdcard/ThangDepZai.log",
        "/sdcard/menu.log",
        "/data/local/tmp/menu.log"
    };
    for (int i = 0; i < 4; i++) {
        if (FileExists(files[i])) remove(files[i]);
    }
}

static void ForceStopGame() {
    if (g_gamePid <= 0) return;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "am force-stop com.garena.ffvn");
    system(cmd);
    kill(g_gamePid, SIGKILL);
    g_gamePid = -1;
    g_libil2cppBase = 0;
    g_espCount.store(0);
    g_matchEnded.store(false);
}

static void ResetGuestAccount() {
    system("pm clear com.garena.ffvn");
    system("rm -rf /data/data/com.garena.ffvn/shared_prefs");
    system("rm -rf /data/data/com.garena.ffvn/databases");
    system("rm -rf /data/data/com.garena.ffvn/files");
    system("rm -rf /sdcard/Android/data/com.garena.ffvn/files");
    system("am force-stop com.garena.ffvn");
    g_gamePid = -1;
    g_libil2cppBase = 0;
    g_espCount.store(0);
    g_matchEnded.store(false);
    LOGI("Reset guest account done");
}

static void StrongBypass() {
    if (!g_strongBypass.load()) return;
    if (DetectFrida() || DetectDebugger() || DetectEmulator() || DetectRootArtifacts()) {
        g_bypassActive.store(true);
        g_detected.store(true);
        g_aimBot.store(false);
        g_esp.store(false);
    } else {
        g_bypassActive.store(false);
    }
    if (g_antiScan.load()) {
        CleanSuspiciousLogs();
    }
}

static int FindGamePid(const char* pkg) {
    DIR* dir = opendir("/proc");
    if (!dir) return -1;
    struct dirent* e;
    int found = -1;
    while ((e = readdir(dir)) != NULL) {
        int pid = atoi(e->d_name);
        if (pid <= 0) continue;
        char path[64];
        snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        char buf[256] = {0};
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n > 0 && strstr(buf, pkg)) {
            found = pid;
            break;
        }
    }
    closedir(dir);
    return found;
}

static uintptr_t FindLibBase(pid_t pid, const char* libName) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    uintptr_t base = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, libName)) {
            base = (uintptr_t)strtoull(line, NULL, 16);
            break;
        }
    }
    fclose(f);
    return base;
}

static bool ReadMem(pid_t pid, uintptr_t addr, void* buf, size_t size) {
    if (pid <= 0 || !addr) return false;
    struct iovec local = { buf, size };
    struct iovec remote = { (void*)addr, size };
    return process_vm_readv(pid, &local, 1, &remote, 1, 0) == (ssize_t)size;
}

static bool WriteMem(pid_t pid, uintptr_t addr, void* buf, size_t size) {
    if (pid <= 0 || !addr) return false;
    struct iovec local = { buf, size };
    struct iovec remote = { (void*)addr, size };
    return process_vm_writev(pid, &local, 1, &remote, 1, 0) == (ssize_t)size;
}

template<typename T>
static T ReadAt(uintptr_t addr) {
    T val;
    if (!ReadMem(g_gamePid, addr, &val, sizeof(T))) memset(&val, 0, sizeof(T));
    return val;
}

template<typename T>
static void WriteAt(uintptr_t addr, T val) {
    WriteMem(g_gamePid, addr, &val, sizeof(T));
}

static Vec3 CalcAngle(Vec3 cam, Vec3 target) {
    Vec3 dir = target - cam;
    float hyp = sqrtf(dir.x * dir.x + dir.z * dir.z);
    Vec3 ang;
    ang.x = atan2f(dir.z, dir.x) * (180.0f / PI);
    ang.y = -atan2f(dir.y, hyp) * (180.0f / PI);
    ang.z = 0.0f;
    return ang;
}

static void SmoothAngle(Vec3& cur, Vec3 target, float smooth) {
    cur.x += (target.x - cur.x) * smooth;
    cur.y += (target.y - cur.y) * smooth;
    cur.z += (target.z - cur.z) * smooth;
}

static void AutoExitIfMatchEnded() {
    if (!g_autoExit.load()) return;
    if (!g_matchEnded.load()) return;
    uint64_t endTime = g_matchEndTime.load();
    if (endTime == 0) return;
    if (NowMs() - endTime > 4000) {
        LOGI("Match ended, auto exit game");
        ForceStopGame();
    }
}

static void* EngineLoop(void* arg) {
    while (g_running.load()) {
        usleep(12000);

        StrongBypass();
        if (g_bypassActive.load()) {
            usleep(1500000);
            continue;
        }

        if (!g_aimBot.load() && !g_esp.load()) continue;

        if (g_gamePid <= 0) {
            g_gamePid = FindGamePid("com.garena.ffvn");
            if (g_gamePid > 0) {
                g_libil2cppBase = FindLibBase(g_gamePid, "libil2cpp.so");
                LOGI("PID %d base 0x%lx", g_gamePid, (unsigned long)g_libil2cppBase);
            }
            continue;
        }

        if (kill(g_gamePid, 0) != 0) {
            g_gamePid = -1;
            g_libil2cppBase = 0;
            g_espCount.store(0);
            g_matchEnded.store(false);
            continue;
        }

        if (!g_libil2cppBase) {
            g_libil2cppBase = FindLibBase(g_gamePid, "libil2cpp.so");
            if (!g_libil2cppBase) continue;
        }

        uintptr_t match = ReadAt<uintptr_t>(g_libil2cppBase + Offsets::CurrentMatch);
        if (!match) {
            if (!g_matchEnded.load()) {
                g_matchEndTime.store(NowMs());
                g_matchEnded.store(true);
            }
            AutoExitIfMatchEnded();
            continue;
        } else {
            g_matchEnded.store(false);
        }

        uintptr_t local = ReadAt<uintptr_t>(match + Offsets::LocalPlayer);
        if (!local) continue;

        g_camPos = ReadAt<Vec3>(local + Offsets::MainCameraTransform);
        uintptr_t aimRot = ReadAt<uintptr_t>(local + Offsets::AimRotation);
        if (!aimRot) continue;

        uintptr_t dict = ReadAt<uintptr_t>(match + Offsets::DictionaryEntities);
        if (!dict) continue;

        int count = ReadAt<int>(dict + 0x28);
        if (count <= 0 || count > 200) { g_espCount.store(0); continue; }
        uintptr_t list = ReadAt<uintptr_t>(dict + 0x20);
        if (!list) continue;

        Vec3 bestTarget;
        bestTarget.x = bestTarget.y = bestTarget.z = 0.0f;
        float bestDist = g_fov.load();
        int espIdx = 0;
        bool doEsp = g_esp.load();
        bool doAim = g_aimBot.load();
        float maxDist = g_espMaxDist.load();

        for (int i = 0; i < count && i < 50; i++) {
            uintptr_t player = ReadAt<uintptr_t>(list + (i * 0x18) + 0x8);
            if (!player || player == local) continue;
            if (ReadAt<bool>(player + Offsets::Player_IsDead)) continue;

            uintptr_t shadow = ReadAt<uintptr_t>(player + Offsets::Player_ShadowBase);
            if (!shadow) continue;

            Vec3 headPos = ReadAt<Vec3>(shadow + Offsets::Bone_Head);
            Vec3 bodyPos = ReadAt<Vec3>(shadow + Offsets::Bone_Neck);
            float dist = g_camPos.Distance(headPos);

            if (doEsp && dist <= maxDist && espIdx < 64) {
                g_espList[espIdx].head = headPos;
                g_espList[espIdx].body = bodyPos;
                g_espList[espIdx].dist = dist;
                espIdx++;
            }

            if (doAim && dist < bestDist) {
                bestDist = dist;
                bestTarget = headPos;
            }
        }

        g_espCount.store(espIdx);

        if (doAim && bestTarget.x != 0.0f && bestTarget.y != 0.0f && bestTarget.z != 0.0f) {
            Vec3 targetAngle = CalcAngle(g_camPos, bestTarget);
            Vec3 cur = ReadAt<Vec3>(aimRot);
            SmoothAngle(cur, targetAngle, g_smooth.load());
            WriteAt<Vec3>(aimRot, cur);
        }
    }
    return nullptr;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStart(JNIEnv* env, jclass clazz) {
    if (!g_threadCreated) {
        g_running.store(true);
        if (pthread_create(&g_thread, nullptr, EngineLoop, nullptr) == 0) {
            pthread_detach(g_thread);
            g_threadCreated = true;
        }
    }
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStop(JNIEnv* env, jclass clazz) {
    g_running.store(false);
    g_aimBot.store(false);
    g_esp.store(false);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAimBot(JNIEnv* env, jclass clazz, jboolean en) {
    g_aimBot.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetEsp(JNIEnv* env, jclass clazz, jboolean en) {
    g_esp.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetFov(JNIEnv* env, jclass clazz, jint fov) {
    g_fov.store((float)fov);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetSmooth(JNIEnv* env, jclass clazz, jfloat smooth) {
    g_smooth.store(smooth);
}

JNIEXPORT jint JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspCount(JNIEnv* env, jclass clazz) {
    return g_espCount.load();
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspData(JNIEnv* env, jclass clazz) {
    int n = g_espCount.load();
    if (n > 64) n = 64;
    jfloatArray arr = env->NewFloatArray(n * 7);
    float tmp[64 * 7];
    for (int i = 0; i < n; i++) {
        tmp[i * 7 + 0] = g_espList[i].head.x;
        tmp[i * 7 + 1] = g_espList[i].head.y;
        tmp[i * 7 + 2] = g_espList[i].head.z;
        tmp[i * 7 + 3] = g_espList[i].body.x;
        tmp[i * 7 + 4] = g_espList[i].body.y;
        tmp[i * 7 + 5] = g_espList[i].body.z;
        tmp[i * 7 + 6] = g_espList[i].dist;
    }
    env->SetFloatArrayRegion(arr, 0, n * 7, tmp);
    return arr;
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetCamPos(JNIEnv* env, jclass clazz) {
    jfloatArray arr = env->NewFloatArray(3);
    float tmp[3] = {g_camPos.x, g_camPos.y, g_camPos.z};
    env->SetFloatArrayRegion(arr, 0, 3, tmp);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiBan(JNIEnv* env, jclass clazz, jboolean en) {
    g_antiBan.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetBypass(JNIEnv* env, jclass clazz, jboolean en) {
    g_bypass.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetHideModule(JNIEnv* env, jclass clazz, jboolean en) {
    g_hideModule.store(en);
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsDetected(JNIEnv* env, jclass clazz) {
    return g_detected.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAutoExit(JNIEnv* env, jclass clazz, jboolean en) {
    g_autoExit.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetStrongBypass(JNIEnv* env, jclass clazz, jboolean en) {
    g_strongBypass.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiScan(JNIEnv* env, jclass clazz, jboolean en) {
    g_antiScan.store(en);
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsBypassActive(JNIEnv* env, jclass clazz) {
    return g_bypassActive.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsMatchEnded(JNIEnv* env, jclass clazz) {
    return g_matchEnded.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeResetGuest(JNIEnv* env, jclass clazz) {
    ResetGuestAccount();
}

}(match + Offsets::LocalPlayer);
        if (!local) continue;

        g_camPos = ReadAt<Vec3>(local + Offsets::MainCameraTransform);
        uintptr_t aimRot = ReadAt<uintptr_t>(local + Offsets::AimRotation);
        if (!aimRot) continue;

        uintptr_t dict = ReadAt<uintptr_t>(match + Offsets::DictionaryEntities);
        if (!dict) continue;

        int count = ReadAt<int>(dict + 0x28);
        if (count <= 0 || count > 200) { g_espCount.store(0); continue; }
        uintptr_t list = ReadAt<uintptr_t>(dict + 0x20);
        if (!list) continue;

        Vec3 bestTarget = {0, 0, 0};
        float bestDist = g_fov.load();
        int espIdx = 0;
        bool doEsp = g_esp.load();
        bool doAim = g_aimBot.load();
        float maxDist = g_espMaxDist.load();

        for (int i = 0; i < count && i < 50; i++) {
            uintptr_t player = ReadAt<uintptr_t>(list + (i * 0x18) + 0x8);
            if (!player || player == local) continue;
            if (ReadAt<bool>(player + Offsets::Player_IsDead)) continue;

            uintptr_t shadow = ReadAt<uintptr_t>(player + Offsets::Player_ShadowBase);
            if (!shadow) continue;

            Vec3 headPos = ReadAt<Vec3>(shadow + Offsets::Bone_Head);
            Vec3 bodyPos = ReadAt<Vec3>(shadow + Offsets::Bone_Neck);
            float dist = g_camPos.Distance(headPos);

            if (doEsp && dist <= maxDist && espIdx < 64) {
                g_espList[espIdx].head = headPos;
                g_espList[espIdx].body = bodyPos;
                g_espList[espIdx].dist = dist;
                espIdx++;
            }

            if (doAim && dist < bestDist) {
                bestDist = dist;
                bestTarget = headPos;
            }
        }

        g_espCount.store(espIdx);

        if (doAim && bestTarget.x != 0 && bestTarget.y != 0 && bestTarget.z != 0) {
            Vec3 targetAngle = CalcAngle(g_camPos, bestTarget);
            Vec3 cur = ReadAt<Vec3>(aimRot);
            SmoothAngle(cur, targetAngle, g_smooth.load());
            WriteAt<Vec3>(aimRot, cur);
        }
    }
    return nullptr;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStart(JNIEnv* env, jclass clazz) {
    if (!g_running.load()) {
        g_running.store(true);
        pthread_create(&g_thread, nullptr, EngineLoop, nullptr);
        pthread_detach(g_thread);
    }
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStop(JNIEnv* env, jclass clazz) {
    g_running.store(false);
    g_aimBot.store(false);
    g_esp.store(false);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAimBot(JNIEnv* env, jclass clazz, jboolean en) {
    g_aimBot.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetEsp(JNIEnv* env, jclass clazz, jboolean en) {
    g_esp.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetFov(JNIEnv* env, jclass clazz, jint fov) {
    g_fov.store((float)fov);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetSmooth(JNIEnv* env, jclass clazz, jfloat smooth) {
    g_smooth.store(smooth);
}

JNIEXPORT jint JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspCount(JNIEnv* env, jclass clazz) {
    return g_espCount.load();
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspData(JNIEnv* env, jclass clazz) {
    int n = g_espCount.load();
    if (n > 64) n = 64;
    jfloatArray arr = env->NewFloatArray(n * 7);
    float tmp[64 * 7];
    for (int i = 0; i < n; i++) {
        tmp[i * 7 + 0] = g_espList[i].head.x;
        tmp[i * 7 + 1] = g_espList[i].head.y;
        tmp[i * 7 + 2] = g_espList[i].head.z;
        tmp[i * 7 + 3] = g_espList[i].body.x;
        tmp[i * 7 + 4] = g_espList[i].body.y;
        tmp[i * 7 + 5] = g_espList[i].body.z;
        tmp[i * 7 + 6] = g_espList[i].dist;
    }
    env->SetFloatArrayRegion(arr, 0, n * 7, tmp);
    return arr;
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetCamPos(JNIEnv* env, jclass clazz) {
    jfloatArray arr = env->NewFloatArray(3);
    float tmp[3] = {g_camPos.x, g_camPos.y, g_camPos.z};
    env->SetFloatArrayRegion(arr, 0, 3, tmp);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiBan(JNIEnv* env, jclass clazz, jboolean en) {
    g_antiBan.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetBypass(JNIEnv* env, jclass clazz, jboolean en) {
    g_bypass.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetHideModule(JNIEnv* env, jclass clazz, jboolean en) {
    g_hideModule.store(en);
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsDetected(JNIEnv* env, jclass clazz) {
    return g_detected.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAutoExit(JNIEnv* env, jclass clazz, jboolean en) {
    g_autoExit.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetStrongBypass(JNIEnv* env, jclass clazz, jboolean en) {
    g_strongBypass.store(en);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiScan(JNIEnv* env, jclass clazz, jboolean en) {
    g_antiScan.store(en);
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsBypassActive(JNIEnv* env, jclass clazz) {
    return g_bypassActive.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsMatchEnded(JNIEnv* env, jclass clazz) {
    return g_matchEnded.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeResetGuest(JNIEnv* env, jclass clazz) {
    ResetGuestAccount();
}

}(match + Offsets::LocalPlayer);
        if (!local) continue;

        g_camPos = ReadAt<Vec3>(local + Offsets::MainCameraTransform);
        uintptr_t aimRot = ReadAt<uintptr_t>(local + Offsets::AimRotation);
        if (!aimRot) continue;

        uintptr_t dict = ReadAt<uintptr_t>(match + Offsets::DictionaryEntities);
        if (!dict) continue;

        int count = ReadAt<int>(dict + 0x28);
        if (count <= 0 || count > 200) { g_espCount = 0; continue; }
        uintptr_t list = ReadAt<uintptr_t>(dict + 0x20);
        if (!list) continue;

        Vec3 bestTarget = {0, 0, 0};
        float bestDist = g_fov;
        int espIdx = 0;

        for (int i = 0; i < count && i < 50; i++) {
            uintptr_t player = ReadAt<uintptr_t>(list + (i * 0x18) + 0x8);
            if (!player || player == local) continue;
            if (ReadAt<bool>(player + Offsets::Player_IsDead)) continue;

            uintptr_t shadow = ReadAt<uintptr_t>(player + Offsets::Player_ShadowBase);
            if (!shadow) continue;

            Vec3 headPos = ReadAt<Vec3>(shadow + Offsets::Bone_Head);
            Vec3 bodyPos = ReadAt<Vec3>(shadow + Offsets::Bone_Neck);
            float dist = g_camPos.Distance(headPos);

            if (g_esp && dist <= g_espMaxDist && espIdx < 64) {
                g_espList[espIdx].head = headPos;
                g_espList[espIdx].body = bodyPos;
                g_espList[espIdx].dist = dist;
                espIdx++;
            }

            if (g_aimBot && dist < bestDist) {
                bestDist = dist;
                bestTarget = headPos;
            }
        }

        g_espCount = espIdx;

        if (g_aimBot && bestTarget.x != 0 && bestTarget.y != 0 && bestTarget.z != 0) {
            Vec3 targetAngle = CalcAngle(g_camPos, bestTarget);
            Vec3 cur = ReadAt<Vec3>(aimRot);
            SmoothAngle(cur, targetAngle, g_smooth);
            WriteAt<Vec3>(aimRot, cur);
        }
    }
    return nullptr;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStart(JNIEnv* env, jclass clazz) {
    if (!g_running) {
        g_running = true;
        pthread_create(&g_thread, nullptr, EngineLoop, nullptr);
    }
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStop(JNIEnv* env, jclass clazz) {
    g_running = false;
    g_aimBot = false;
    g_esp = false;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAimBot(JNIEnv* env, jclass clazz, jboolean en) {
    g_aimBot = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetEsp(JNIEnv* env, jclass clazz, jboolean en) {
    g_esp = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetFov(JNIEnv* env, jclass clazz, jint fov) {
    g_fov = (float)fov;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetSmooth(JNIEnv* env, jclass clazz, jfloat smooth) {
    g_smooth = smooth;
}

JNIEXPORT jint JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspCount(JNIEnv* env, jclass clazz) {
    return g_espCount;
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspData(JNIEnv* env, jclass clazz) {
    int n = g_espCount;
    if (n > 64) n = 64;
    jfloatArray arr = env->NewFloatArray(n * 7);
    float tmp[64 * 7];
    for (int i = 0; i < n; i++) {
        tmp[i * 7 + 0] = g_espList[i].head.x;
        tmp[i * 7 + 1] = g_espList[i].head.y;
        tmp[i * 7 + 2] = g_espList[i].head.z;
        tmp[i * 7 + 3] = g_espList[i].body.x;
        tmp[i * 7 + 4] = g_espList[i].body.y;
        tmp[i * 7 + 5] = g_espList[i].body.z;
        tmp[i * 7 + 6] = g_espList[i].dist;
    }
    env->SetFloatArrayRegion(arr, 0, n * 7, tmp);
    return arr;
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetCamPos(JNIEnv* env, jclass clazz) {
    jfloatArray arr = env->NewFloatArray(3);
    float tmp[3] = {g_camPos.x, g_camPos.y, g_camPos.z};
    env->SetFloatArrayRegion(arr, 0, 3, tmp);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiBan(JNIEnv* env, jclass clazz, jboolean en) {
    g_antiBan = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetBypass(JNIEnv* env, jclass clazz, jboolean en) {
    g_bypass = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetHideModule(JNIEnv* env, jclass clazz, jboolean en) {
    g_hideModule = en;
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsDetected(JNIEnv* env, jclass clazz) {
    return g_detected ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAutoExit(JNIEnv* env, jclass clazz, jboolean en) {
    g_autoExit = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetStrongBypass(JNIEnv* env, jclass clazz, jboolean en) {
    g_strongBypass = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiScan(JNIEnv* env, jclass clazz, jboolean en) {
    g_antiScan = en;
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsBypassActive(JNIEnv* env, jclass clazz) {
    return g_bypassActive ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsMatchEnded(JNIEnv* env, jclass clazz) {
    return g_matchEnded ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeResetGuest(JNIEnv* env, jclass clazz) {
    ResetGuestAccount();
}

}l + Offsets::MainCameraTransform);
        uintptr_t aimRot = ReadAt<uintptr_t>(local + Offsets::AimRotation);
        if (!aimRot) continue;

        uintptr_t dict = ReadAt<uintptr_t>(match + Offsets::DictionaryEntities);
        if (!dict) continue;

        int count = ReadAt<int>(dict + 0x28);
        if (count <= 0 || count > 200) { g_espCount = 0; continue; }
        uintptr_t list = ReadAt<uintptr_t>(dict + 0x20);
        if (!list) continue;

        Vec3 bestTarget = {0, 0, 0};
        float bestDist = g_fov;
        int espIdx = 0;

        for (int i = 0; i < count && i < 50; i++) {
            uintptr_t player = ReadAt<uintptr_t>(list + (i * 0x18) + 0x8);
            if (!player || player == local) continue;
            if (ReadAt<bool>(player + Offsets::Player_IsDead)) continue;

            uintptr_t shadow = ReadAt<uintptr_t>(player + Offsets::Player_ShadowBase);
            if (!shadow) continue;

            uintptr_t boneMgr = ReadAt<uintptr_t>(shadow + 0x0);
            if (!boneMgr) continue;

            Vec3 headPos = ReadAt<Vec3>(shadow + Offsets::Bone_Head);
            Vec3 bodyPos = ReadAt<Vec3>(shadow + Offsets::Bone_Neck);
            float dist = g_camPos.Distance(headPos);

            if (g_esp && dist <= g_espMaxDist && espIdx < 64) {
                g_espList[espIdx].head = headPos;
                g_espList[espIdx].body = bodyPos;
                g_espList[espIdx].dist = dist;
                espIdx++;
            }

            if (g_aimBot && dist < bestDist) {
                bestDist = dist;
                bestTarget = headPos;
            }
        }

        g_espCount = espIdx;

        if (g_aimBot && bestTarget.x != 0 && bestTarget.y != 0 && bestTarget.z != 0) {
            Vec3 targetAngle = CalcAngle(g_camPos, bestTarget);
            Vec3 cur = ReadAt<Vec3>(aimRot);
            SmoothAngle(cur, targetAngle, g_smooth);
            WriteAt<Vec3>(aimRot, cur);
        }
    }
    return nullptr;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStart(JNIEnv* env, jclass clazz) {
    if (!g_running) {
        g_running = true;
        pthread_create(&g_thread, nullptr, EngineLoop, nullptr);
    }
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStop(JNIEnv* env, jclass clazz) {
    g_running = false;
    g_aimBot = false;
    g_esp = false;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAimBot(JNIEnv* env, jclass clazz, jboolean en) {
    g_aimBot = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetEsp(JNIEnv* env, jclass clazz, jboolean en) {
    g_esp = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetFov(JNIEnv* env, jclass clazz, jint fov) {
    g_fov = (float)fov;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetSmooth(JNIEnv* env, jclass clazz, jfloat smooth) {
    g_smooth = smooth;
}

JNIEXPORT jint JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspCount(JNIEnv* env, jclass clazz) {
    return g_espCount;
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspData(JNIEnv* env, jclass clazz) {
    int n = g_espCount;
    if (n > 64) n = 64;
    jfloatArray arr = env->NewFloatArray(n * 7);
    float tmp[64 * 7];
    for (int i = 0; i < n; i++) {
        tmp[i * 7 + 0] = g_espList[i].head.x;
        tmp[i * 7 + 1] = g_espList[i].head.y;
        tmp[i * 7 + 2] = g_espList[i].head.z;
        tmp[i * 7 + 3] = g_espList[i].body.x;
        tmp[i * 7 + 4] = g_espList[i].body.y;
        tmp[i * 7 + 5] = g_espList[i].body.z;
        tmp[i * 7 + 6] = g_espList[i].dist;
    }
    env->SetFloatArrayRegion(arr, 0, n * 7, tmp);
    return arr;
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetCamPos(JNIEnv* env, jclass clazz) {
    jfloatArray arr = env->NewFloatArray(3);
    float tmp[3] = {g_camPos.x, g_camPos.y, g_camPos.z};
    env->SetFloatArrayRegion(arr, 0, 3, tmp);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiBan(JNIEnv* env, jclass clazz, jboolean en) {
    g_antiBan = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetBypass(JNIEnv* env, jclass clazz, jboolean en) {
    g_bypass = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetHideModule(JNIEnv* env, jclass clazz, jboolean en) {
    g_hideModule = en;
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsDetected(JNIEnv* env, jclass clazz) {
    return g_detected ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAutoExit(JNIEnv* env, jclass clazz, jboolean en) {
    g_autoExit = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetStrongBypass(JNIEnv* env, jclass clazz, jboolean en) {
    g_strongBypass = en;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiScan(JNIEnv* env, jclass clazz, jboolean en) {
    g_antiScan = en;
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsBypassActive(JNIEnv* env, jclass clazz) {
    return g_bypassActive ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsMatchEnded(JNIEnv* env, jclass clazz) {
    return g_matchEnded ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeResetGuest(JNIEnv* env, jclass clazz) {
    ResetGuestAccount();
}

}
