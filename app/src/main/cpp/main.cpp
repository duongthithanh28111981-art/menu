#include <jni.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <signal.h>
#include <pthread.h>
#include <sys/uio.h>
#include <time.h>
#include <android/log.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ThangDepZai", __VA_ARGS__)
#define PI 3.14159265f

struct Vec3 { float x, y, z; };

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

static bool g_run = false;
static bool g_aim = false;
static bool g_esp = false;
static float g_fov = 120.0f;
static float g_smooth = 0.45f;
static pid_t g_pid = -1;
static uintptr_t g_base = 0;
static pthread_t g_th;

static bool readm(uintptr_t a, void* b, size_t s) {
    if (!a) return false;
    struct iovec l = { b, s }, r = { (void*)a, s };
    return process_vm_readv(g_pid, &l, 1, &r, 1, 0) == (ssize_t)s;
}

static bool writem(uintptr_t a, void* b, size_t s) {
    if (!a) return false;
    struct iovec l = { b, s }, r = { (void*)a, s };
    return process_vm_writev(g_pid, &l, 1, &r, 1, 0) == (ssize_t)s;
}

template<typename T>
static T rd(uintptr_t a) { T v = {}; readm(a, &v, sizeof(T)); return v; }

static pid_t find_pid(const char* pkg) {
    DIR* d = opendir("/proc");
    if (!d) return -1;
    struct dirent* e;
    pid_t res = -1;
    while ((e = readdir(d))) {
        int pid = atoi(e->d_name);
        if (pid <= 0) continue;
        char p[64], b[256] = {0};
        snprintf(p, sizeof(p), "/proc/%d/cmdline", pid);
        int f = open(p, O_RDONLY);
        if (f < 0) continue;
        read(f, b, sizeof(b) - 1);
        close(f);
        if (strstr(b, pkg)) { res = pid; break; }
    }
    closedir(d);
    return res;
}

static uintptr_t find_base(pid_t pid, const char* lib) {
    char p[64], l[512];
    snprintf(p, sizeof(p), "/proc/%d/maps", pid);
    FILE* f = fopen(p, "r");
    if (!f) return 0;
    uintptr_t b = 0;
    while (fgets(l, sizeof(l), f)) {
        if (strstr(l, lib)) { b = strtoull(l, NULL, 16); break; }
    }
    fclose(f);
    return b;
}

static Vec3 calc_angle(Vec3 c, Vec3 t) {
    float dx = t.x - c.x, dy = t.y - c.y, dz = t.z - c.z;
    float hyp = sqrtf(dx * dx + dz * dz);
    Vec3 a;
    a.x = atan2f(dz, dx) * (180.0f / PI);
    a.y = -atan2f(dy, hyp) * (180.0f / PI);
    a.z = 0.0f;
    return a;
}

static void* loop(void*) {
    while (g_run) {
        usleep(12000);
        if (!g_aim && !g_esp) continue;

        if (g_pid <= 0) {
            g_pid = find_pid("com.garena.ffvn");
            if (g_pid > 0) g_base = find_base(g_pid, "libil2cpp.so");
            continue;
        }
        if (kill(g_pid, 0) != 0) { g_pid = -1; g_base = 0; continue; }
        if (!g_base) { g_base = find_base(g_pid, "libil2cpp.so"); if (!g_base) continue; }

        uintptr_t match = rd<uintptr_t>(g_base + Offsets::CurrentMatch);
        if (!match) continue;
        uintptr_t local = rd<uintptr_t>(match + Offsets::LocalPlayer);
        if (!local) continue;

        Vec3 cam = rd<Vec3>(local + Offsets::MainCameraTransform);
        uintptr_t aim = rd<uintptr_t>(local + Offsets::AimRotation);
        if (!aim) continue;

        uintptr_t dict = rd<uintptr_t>(match + Offsets::DictionaryEntities);
        if (!dict) continue;
        int cnt = rd<int>(dict + 0x28);
        uintptr_t list = rd<uintptr_t>(dict + 0x20);
        if (cnt <= 0 || cnt > 200 || !list) continue;

        Vec3 best = {0, 0, 0};
        float bd = g_fov;

        for (int i = 0; i < cnt && i < 50; i++) {
            uintptr_t p = rd<uintptr_t>(list + (i * 0x18) + 0x8);
            if (!p || p == local) continue;
            if (rd<bool>(p + Offsets::Player_IsDead)) continue;
            uintptr_t sh = rd<uintptr_t>(p + Offsets::Player_ShadowBase);
            if (!sh) continue;

            Vec3 hp = rd<Vec3>(sh + Offsets::Bone_Head);
            float d = sqrtf((hp.x - cam.x) * (hp.x - cam.x) +
                            (hp.y - cam.y) * (hp.y - cam.y) +
                            (hp.z - cam.z) * (hp.z - cam.z));
            if (g_aim && d < bd) { bd = d; best = hp; }
        }

        if (g_aim && best.x != 0 && best.y != 0 && best.z != 0) {
            Vec3 ta = calc_angle(cam, best);
            Vec3 cur = rd<Vec3>(aim);
            cur.x += (ta.x - cur.x) * g_smooth;
            cur.y += (ta.y - cur.y) * g_smooth;
            cur.z += (ta.z - cur.z) * g_smooth;
            writem(aim, &cur, sizeof(cur));
        }
    }
    return nullptr;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStart(JNIEnv*, jclass) {
    if (!g_run) {
        g_run = true;
        pthread_create(&g_th, nullptr, loop, nullptr);
        pthread_detach(g_th);
    }
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeStop(JNIEnv*, jclass) {
    g_run = false;
    g_aim = false;
    g_esp = false;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAimBot(JNIEnv*, jclass, jboolean e) {
    g_aim = e;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetEsp(JNIEnv*, jclass, jboolean e) {
    g_esp = e;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetFov(JNIEnv*, jclass, jint f) {
    g_fov = (float)f;
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetSmooth(JNIEnv*, jclass, jfloat s) {
    g_smooth = s;
}

JNIEXPORT jint JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspCount(JNIEnv*, jclass) {
    return 0;
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetEspData(JNIEnv* env, jclass) {
    return env->NewFloatArray(0);
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeGetCamPos(JNIEnv* env, jclass) {
    return env->NewFloatArray(0);
}

JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiBan(JNIEnv*, jclass, jboolean) {}
JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetBypass(JNIEnv*, jclass, jboolean) {}
JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetHideModule(JNIEnv*, jclass, jboolean) {}
JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsDetected(JNIEnv*, jclass) { return JNI_FALSE; }
JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAutoExit(JNIEnv*, jclass, jboolean) {}
JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetStrongBypass(JNIEnv*, jclass, jboolean) {}
JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiScan(JNIEnv*, jclass, jboolean) {}
JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsBypassActive(JNIEnv*, jclass) { return JNI_FALSE; }
JNIEXPORT jboolean JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeIsMatchEnded(JNIEnv*, jclass) { return JNI_FALSE; }
JNIEXPORT void JNICALL
Java_com_ducthang_thangdepzai_MenuService_nativeResetGuest(JNIEnv*, jclass) {
    system("pm clear com.garena.ffvn");
}

}re(false);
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
