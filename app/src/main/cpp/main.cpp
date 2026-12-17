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
#include <android/log.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ThangDepZai", __VA_ARGS__)
#define PI 3.14159265f

struct Vec3 { float x, y, z; };

static const uintptr_t O_CurrentMatch = 0x90;
static const uintptr_t O_LocalPlayer = 0x680;
static const uintptr_t O_Dict = 0x128;
static const uintptr_t O_IsDead = 0x25F8;
static const uintptr_t O_Shadow = 0x58;
static const uintptr_t O_Cam = 0x460;
static const uintptr_t O_AimRot = 0x1C9C;
static const uintptr_t O_Head = 0x08;
static const uintptr_t O_Neck = 0x06;

static bool g_run=false, g_aim=false, g_esp=false;
static float g_fov=120.0f, g_smooth=0.45f;
static pid_t g_pid=-1;
static uintptr_t g_base=0;
static pthread_t g_th;

static bool rmem(uintptr_t a, void* b, size_t s){
    if(!a) return false;
    struct iovec l{b,s}, r{(void*)a,s};
    return process_vm_readv(g_pid,&l,1,&r,1,0)==(ssize_t)s;
}

static bool wmem(uintptr_t a, void* b, size_t s){
    if(!a) return false;
    struct iovec l{b,s}, r{(void*)a,s};
    return process_vm_writev(g_pid,&l,1,&r,1,0)==(ssize_t)s;
}

template<typename T>
static T rd(uintptr_t a){ T v={}; rmem(a,&v,sizeof(T)); return v; }

static pid_t find_pid(const char* pkg){
    DIR* d=opendir("/proc");
    if(!d) return -1;
    struct dirent* e;
    pid_t res=-1;
    while((e=readdir(d))){
        int p=atoi(e->d_name);
        if(p<=0) continue;
        char path[64], buf[256]={0};
        snprintf(path,sizeof(path),"/proc/%d/cmdline",p);
        int f=open(path,O_RDONLY);
        if(f<0) continue;
        read(f,buf,sizeof(buf)-1);
        close(f);
        if(strstr(buf,pkg)){ res=p; break; }
    }
    closedir(d);
    return res;
}

static uintptr_t find_base(pid_t pid, const char* lib){
    char path[64], line[512];
    snprintf(path,sizeof(path),"/proc/%d/maps",pid);
    FILE* f=fopen(path,"r");
    if(!f) return 0;
    uintptr_t b=0;
    while(fgets(line,sizeof(line),f)){
        if(strstr(line,lib)){ b=strtoull(line,NULL,16); break; }
    }
    fclose(f);
    return b;
}

static Vec3 aim_angle(Vec3 c, Vec3 t){
    float dx=t.x-c.x, dy=t.y-c.y, dz=t.z-c.z;
    float hyp=sqrtf(dx*dx+dz*dz);
    Vec3 a;
    a.x=atan2f(dz,dx)*(180.0f/PI);
    a.y=-atan2f(dy,hyp)*(180.0f/PI);
    a.z=0;
    return a;
}

static void* loop(void*){
    while(g_run){
        usleep(12000);
        if(!g_aim && !g_esp) continue;
        if(g_pid<=0){
            g_pid=find_pid("com.garena.ffvn");
            if(g_pid>0) g_base=find_base(g_pid,"libil2cpp.so");
            continue;
        }
        if(kill(g_pid,0)!=0){ g_pid=-1; g_base=0; continue; }
        if(!g_base){ g_base=find_base(g_pid,"libil2cpp.so"); if(!g_base) continue; }

        uintptr_t match=rd<uintptr_t>(g_base+O_CurrentMatch);
        if(!match) continue;
        uintptr_t local=rd<uintptr_t>(match+O_LocalPlayer);
        if(!local) continue;

        Vec3 cam=rd<Vec3>(local+O_Cam);
        uintptr_t aim=rd<uintptr_t>(local+O_AimRot);
        if(!aim) continue;

        uintptr_t dict=rd<uintptr_t>(match+O_Dict);
        if(!dict) continue;
        int cnt=rd<int>(dict+0x28);
        uintptr_t list=rd<uintptr_t>(dict+0x20);
        if(cnt<=0||cnt>200||!list) continue;

        Vec3 best={0,0,0};
        float bd=g_fov;

        for(int i=0;i<cnt&&i<50;i++){
            uintptr_t p=rd<uintptr_t>(list+(i*0x18)+0x8);
            if(!p||p==local) continue;
            if(rd<bool>(p+O_IsDead)) continue;
            uintptr_t sh=rd<uintptr_t>(p+O_Shadow);
            if(!sh) continue;
            Vec3 hp=rd<Vec3>(sh+O_Head);
            float d=sqrtf((hp.x-cam.x)*(hp.x-cam.x)+
                          (hp.y-cam.y)*(hp.y-cam.y)+
                          (hp.z-cam.z)*(hp.z-cam.z));
            if(g_aim && d<bd){ bd=d; best=hp; }
        }

        if(g_aim && best.x!=0 && best.y!=0 && best.z!=0){
            Vec3 ta=aim_angle(cam,best);
            Vec3 cur=rd<Vec3>(aim);
            cur.x+=(ta.x-cur.x)*g_smooth;
            cur.y+=(ta.y-cur.y)*g_smooth;
            cur.z+=(ta.z-cur.z)*g_smooth;
            wmem(aim,&cur,sizeof(cur));
        }
    }
    return nullptr;
}

extern "C" {

JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeStart(JNIEnv*, jclass){
    if(!g_run){ g_run=true; pthread_create(&g_th,nullptr,loop,nullptr); pthread_detach(g_th); }
}
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeStop(JNIEnv*, jclass){
    g_run=false; g_aim=false; g_esp=false;
}
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetAimBot(JNIEnv*, jclass, jboolean e){ g_aim=e; }
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetEsp(JNIEnv*, jclass, jboolean e){ g_esp=e; }
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetFov(JNIEnv*, jclass, jint f){ g_fov=(float)f; }
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetSmooth(JNIEnv*, jclass, jfloat s){ g_smooth=s; }
JNIEXPORT jint JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeGetEspCount(JNIEnv*, jclass){ return 0; }
JNIEXPORT jfloatArray JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeGetEspData(JNIEnv* env, jclass){ return env->NewFloatArray(0); }
JNIEXPORT jfloatArray JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeGetCamPos(JNIEnv* env, jclass){ return env->NewFloatArray(0); }
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiBan(JNIEnv*, jclass, jboolean){}
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetBypass(JNIEnv*, jclass, jboolean){}
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetHideModule(JNIEnv*, jclass, jboolean){}
JNIEXPORT jboolean JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeIsDetected(JNIEnv*, jclass){ return JNI_FALSE; }
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetAutoExit(JNIEnv*, jclass, jboolean){}
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetStrongBypass(JNIEnv*, jclass, jboolean){}
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeSetAntiScan(JNIEnv*, jclass, jboolean){}
JNIEXPORT jboolean JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeIsBypassActive(JNIEnv*, jclass){ return JNI_FALSE; }
JNIEXPORT jboolean JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeIsMatchEnded(JNIEnv*, jclass){ return JNI_FALSE; }
JNIEXPORT void JNICALL Java_com_ducthang_thangdepzai_MenuService_nativeResetGuest(JNIEnv*, jclass){ system("pm clear com.garena.ffvn"); }

}
