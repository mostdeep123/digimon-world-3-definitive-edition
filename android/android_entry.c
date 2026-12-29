/* Android SDL3 main entry & JNI bridge:
 * 1. Resolves app external/internal storage dir and prepares <files>/game and <files>/logs.
 * 2. Runs the parallel touch launcher (launcher/main_android.c).
 * 3. Configures DW3_TOUCH_PAD, DW3_LOG, and runs dw3_game_main() in-process. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <unistd.h>

#include "touch_pad.h"
#include "dw3_mp_transport.h"

extern char game_dir[512];
extern int dw3_android_launcher_run(int kind, const char *script, int *out_touch_pad, int *out_log_level,
                                    char *out_disc, size_t out_disc_sz);
extern int dw3_game_main(int argc, char **argv);

static char android_files_dir[512];
static volatile int saf_done;
static volatile int saf_ok;
static volatile int log_export_done;
static volatile int log_export_ok;

static jmethodID mp_method(JNIEnv *env, jobject activity, const char *name, const char *signature) {
    jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, name, signature) : NULL;
    if (cls) (*env)->DeleteLocalRef(env, cls);
    return method;
}

int dw3_mp_transport_start(const char *url, const char *role, const char *resume_token) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || (*env)->PushLocalFrame(env, 8) != 0) return 0;
    jmethodID method = mp_method(env, activity, "multiplayerStart", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Z");
    jstring jurl = (*env)->NewStringUTF(env, url ? url : "");
    jstring jrole = (*env)->NewStringUTF(env, role ? role : "");
    jstring jtoken = (*env)->NewStringUTF(env, resume_token ? resume_token : "");
    jboolean ok = method && jurl && jrole && jtoken ? (*env)->CallStaticBooleanMethod(env, (*env)->GetObjectClass(env, activity), method, jurl, jrole, jtoken) : JNI_FALSE;
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok = JNI_FALSE; }
    (*env)->PopLocalFrame(env, NULL);
    return ok == JNI_TRUE;
}

void dw3_mp_transport_stop(void) {
    dw3_mp_transport_udp_stop();
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || (*env)->PushLocalFrame(env, 4) != 0) return;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerStop", "()V") : NULL;
    if (method) (*env)->CallStaticVoidMethod(env, cls, method);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
}

int dw3_mp_transport_udp_start(const char *url, const char *role, const char *token, int port) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    jmethodID method;
    jclass cls;
    jstring jurl, jrole, jtoken;
    jboolean ok;
    if (!env || !activity || !url || !role || !token || (*env)->PushLocalFrame(env, 8) != 0) return 0;
    cls = (*env)->GetObjectClass(env, activity);
    method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerUdpStart", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)Z") : NULL;
    jurl = (*env)->NewStringUTF(env, url);
    jrole = (*env)->NewStringUTF(env, role);
    jtoken = (*env)->NewStringUTF(env, token);
    ok = method && jurl && jrole && jtoken ? (*env)->CallStaticBooleanMethod(env, cls, method, jurl, jrole, jtoken, (jint)port) : JNI_FALSE;
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok = JNI_FALSE; }
    (*env)->PopLocalFrame(env, NULL);
    return ok == JNI_TRUE;
}

void dw3_mp_transport_udp_stop(void) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || (*env)->PushLocalFrame(env, 4) != 0) return;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerUdpStop", "()V") : NULL;
    if (method) (*env)->CallStaticVoidMethod(env, cls, method);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
}

int dw3_mp_transport_udp_send(const char *frame) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || !frame || (*env)->PushLocalFrame(env, 6) != 0) return 0;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerUdpSend", "(Ljava/lang/String;)Z") : NULL;
    jstring jframe = (*env)->NewStringUTF(env, frame);
    jboolean ok = method && jframe ? (*env)->CallStaticBooleanMethod(env, cls, method, jframe) : JNI_FALSE;
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok = JNI_FALSE; }
    (*env)->PopLocalFrame(env, NULL);
    return ok == JNI_TRUE;
}

int dw3_mp_transport_udp_ready(void) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || (*env)->PushLocalFrame(env, 4) != 0) return 0;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerUdpReady", "()Z") : NULL;
    jboolean ready = method ? (*env)->CallStaticBooleanMethod(env, cls, method) : JNI_FALSE;
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ready = JNI_FALSE; }
    (*env)->PopLocalFrame(env, NULL);
    return ready == JNI_TRUE;
}

int dw3_mp_transport_udp_poll(char *out, size_t out_size) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    int n = 0;
    if (!env || !activity || !out || out_size == 0 || (*env)->PushLocalFrame(env, 6) != 0) return 0;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerUdpPoll", "()Ljava/lang/String;") : NULL;
    jstring result = method ? (jstring)(*env)->CallStaticObjectMethod(env, cls, method) : NULL;
    if (result) {
        const char *utf = (*env)->GetStringUTFChars(env, result, NULL);
        if (utf) {
            size_t len = strlen(utf);
            if (len + 1 <= out_size) { memcpy(out, utf, len + 1); n = (int)len; }
            (*env)->ReleaseStringUTFChars(env, result, utf);
        }
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    return n;
}

int dw3_mp_transport_send_movement(const char *frame) {
    if (dw3_mp_transport_udp_send(frame)) return 1;
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || !frame || (*env)->PushLocalFrame(env, 6) != 0) return 0;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerSendMovement", "(Ljava/lang/String;)Z") : NULL;
    jstring jframe = (*env)->NewStringUTF(env, frame);
    jboolean ok = method && jframe ? (*env)->CallStaticBooleanMethod(env, cls, method, jframe) : JNI_FALSE;
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok = JNI_FALSE; }
    (*env)->PopLocalFrame(env, NULL);
    return ok == JNI_TRUE;
}

int dw3_mp_transport_send(const char *frame) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || !frame || (*env)->PushLocalFrame(env, 6) != 0) return 0;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerSend", "(Ljava/lang/String;)Z") : NULL;
    jstring jframe = (*env)->NewStringUTF(env, frame);
    jboolean ok = method && jframe ? (*env)->CallStaticBooleanMethod(env, cls, method, jframe) : JNI_FALSE;
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok = JNI_FALSE; }
    (*env)->PopLocalFrame(env, NULL);
    return ok == JNI_TRUE;
}

int dw3_mp_transport_poll(char *out, size_t out_size) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || !out || out_size == 0 || (*env)->PushLocalFrame(env, 6) != 0) return 0;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "multiplayerPoll", "()Ljava/lang/String;") : NULL;
    jstring result = method ? (jstring)(*env)->CallStaticObjectMethod(env, cls, method) : NULL;
    int n = 0;
    if (result) {
        const char *utf = (*env)->GetStringUTFChars(env, result, NULL);
        if (utf) {
            size_t len = strlen(utf);
            if (len + 1 <= out_size) { memcpy(out, utf, len + 1); n = (int)len; }
            (*env)->ReleaseStringUTFChars(env, result, utf);
        }
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    if (n == 0) n = dw3_mp_transport_udp_poll(out, out_size);
    return n;
}

JNIEXPORT void JNICALL Java_com_al4xdev_dw2003_Dw3Activity_nativeSetFilesDir(JNIEnv *env, jclass cls, jstring jdir) {
    (void)cls;
    if (!jdir) return;
    const char *s = (*env)->GetStringUTFChars(env, jdir, NULL);
    if (s) {
        snprintf(android_files_dir, sizeof(android_files_dir), "%s", s);
        (*env)->ReleaseStringUTFChars(env, jdir, s);
    }
}

JNIEXPORT void JNICALL Java_com_al4xdev_dw2003_Dw3Activity_nativeOnDiscPicked(JNIEnv *env, jclass cls, jboolean ok) {
    (void)env;
    (void)cls;
    saf_ok = ok ? 1 : 0;
    saf_done = 1;
}

JNIEXPORT void JNICALL Java_com_al4xdev_dw2003_Dw3Activity_nativeOnLogsExported(JNIEnv *env, jclass cls, jboolean ok) {
    (void)env;
    (void)cls;
    log_export_ok = ok ? 1 : 0;
    log_export_done = 1;
}

int android_export_logs_file(const char *path, const char *name) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity || !path || !name) return -1;

    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID mid = (*env)->GetMethodID(env, cls, "exportLogsFile", "(Ljava/lang/String;Ljava/lang/String;)V");
    if (!mid) {
        (*env)->DeleteLocalRef(env, cls);
        (*env)->DeleteLocalRef(env, activity);
        return -1;
    }
    jstring jpath = (*env)->NewStringUTF(env, path);
    jstring jname = (*env)->NewStringUTF(env, name);
    if (!jpath || !jname) {
        if (jpath) (*env)->DeleteLocalRef(env, jpath);
        if (jname) (*env)->DeleteLocalRef(env, jname);
        (*env)->DeleteLocalRef(env, cls);
        (*env)->DeleteLocalRef(env, activity);
        return -1;
    }

    log_export_done = 0;
    log_export_ok = 0;
    (*env)->CallVoidMethod(env, activity, mid, jpath, jname);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        log_export_done = 1;
    }
    (*env)->DeleteLocalRef(env, jpath);
    (*env)->DeleteLocalRef(env, jname);
    (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, activity);

    while (!log_export_done) {
        SDL_PumpEvents();
        SDL_Delay(25);
    }
    return log_export_ok ? 0 : -1;
}

int android_pick_disc_files(void) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (!env || !activity) return -1;

    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID mid = (*env)->GetMethodID(env, cls, "pickDiscFiles", "()V");
    if (!mid) {
        (*env)->DeleteLocalRef(env, cls);
        (*env)->DeleteLocalRef(env, activity);
        return -1;
    }

    saf_done = 0;
    saf_ok = 0;
    (*env)->CallVoidMethod(env, activity, mid);
    (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, activity);

    while (!saf_done) {
        SDL_PumpEvents();
        SDL_Delay(25);
    }
    return saf_ok ? 0 : -1;
}

/* launcher/cloud.c's HTTP on Android: Dw3Activity.httpRequest (HttpURLConnection). headers is "Name: value\n" lines;
 * body may be NULL. On success *body_out is a malloc'd, NUL-terminated copy of the response body (any status) and
 * resp_headers holds "Name: value\n" lines; returns -1 when no HTTP response arrived at all. Runs on the SDL thread,
 * which never returns to Java, so every local reference lives in a frame popped before returning. */
int android_http_request(const char *method, const char *url, const char *headers, const void *body, size_t body_len,
                         int *status_out, char **body_out, size_t *body_len_out, char *resp_headers,
                         size_t resp_headers_n) {
    *status_out = 0;
    *body_out = NULL;
    *body_len_out = 0;
    if (resp_headers_n) resp_headers[0] = 0;
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (!env || (*env)->PushLocalFrame(env, 16) != 0) return -1;
    int rc = -1;
    jobject activity = (jobject)SDL_GetAndroidActivity();
    /* FindClass on a native thread only sees the system class loader; the activity's class comes from the app's. */
    jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
    jmethodID mid = cls ? (*env)->GetStaticMethodID(env, cls, "httpRequest",
                                                     "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[B[I[Ljava/lang/String;)[B")
                        : NULL;
    if (!mid) goto out;
    jstring jm = (*env)->NewStringUTF(env, method);
    jstring ju = (*env)->NewStringUTF(env, url);
    jstring jh = (*env)->NewStringUTF(env, headers ? headers : "");
    jbyteArray jb = NULL;
    if (body) {
        jb = (*env)->NewByteArray(env, (jsize)body_len);
        if (jb) (*env)->SetByteArrayRegion(env, jb, 0, (jsize)body_len, (const jbyte *)body);
    }
    jintArray jst = (*env)->NewIntArray(env, 1);
    jclass str_cls = (*env)->FindClass(env, "java/lang/String");
    jobjectArray jhdr = str_cls ? (*env)->NewObjectArray(env, 1, str_cls, NULL) : NULL;
    if (!jm || !ju || !jh || (body && !jb) || !jst || !jhdr) goto out;

    jbyteArray jres = (jbyteArray)(*env)->CallStaticObjectMethod(env, cls, mid, jm, ju, jh, jb, jst, jhdr);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        goto out;
    }
    if (!jres) goto out;
    jint st = 0;
    (*env)->GetIntArrayRegion(env, jst, 0, 1, &st);
    jsize n = (*env)->GetArrayLength(env, jres);
    char *buf = malloc((size_t)n + 1);
    if (!buf) goto out;
    (*env)->GetByteArrayRegion(env, jres, 0, n, (jbyte *)buf);
    buf[n] = 0;
    jstring jrh = (jstring)(*env)->GetObjectArrayElement(env, jhdr, 0);
    if (jrh && resp_headers_n) {
        const char *h = (*env)->GetStringUTFChars(env, jrh, NULL);
        if (h) {
            snprintf(resp_headers, resp_headers_n, "%s", h);
            (*env)->ReleaseStringUTFChars(env, jrh, h);
        }
    }
    *status_out = st;
    *body_out = buf;
    *body_len_out = (size_t)n;
    rc = 0;
out:
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    return rc;
}

static void ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) mkdir(path, 0755);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    const char *base = android_files_dir[0] ? android_files_dir : SDL_GetAndroidExternalStoragePath();
    if (!base || !base[0]) base = SDL_GetAndroidInternalStoragePath();
    if (!base || !base[0]) base = ".";

    ensure_dir(base);
    chdir(base);
    setenv("XDG_CACHE_HOME", base, 1);
    snprintf(game_dir, sizeof(game_dir), "%s", base);

    char sub[640];
    snprintf(sub, sizeof(sub), "%s/game", base);
    ensure_dir(sub);
    snprintf(sub, sizeof(sub), "%s/logs", base);
    ensure_dir(sub);

    int touch_pad = 1;
    int log_level = 0;
    char disc[1200] = "";

    int lrc = dw3_android_launcher_run(1 /* PLAT_SDL */, NULL, &touch_pad, &log_level, disc, sizeof(disc));
    if (lrc != 0 || !disc[0]) {
        return 0;
    }

    dw3_touch_pad_set_enabled(touch_pad);
    setenv("DW3_TOUCH_PAD", touch_pad ? "1" : "0", 1);
    /* No DW3_PAD_REMAP: that is for the handheld's SDL2 runtime, which has no pad map of its own. This SDL3 runtime maps
     * the gamepad from settings.json (input.gamepad), so pad.map on top would permute it a second time, and would
     * permute the touch pad's buttons, which are already the PS1 buttons they show. */
    setenv("DW3_LOG", log_level == 2 ? "heavy" : log_level == 1 ? "soft" : "off", 1);
    {
        /* Debugging over adb without a rebuild: `adb shell setprop debug.dw3.present vsync` (or mailbox, immediate)
         * picks the swapchain's present mode (render_gpu.c); unset, the runtime's own choice */
        char present[PROP_VALUE_MAX], blend[PROP_VALUE_MAX];
        if (__system_property_get("debug.dw3.present", present) > 0) {
            setenv("DW3_PRESENT", present, 1);
        }
        /* debug.dw3.blend shader: the rasteriser's exact semi-transparency, from background copies (render_gpu.c) */
        if (__system_property_get("debug.dw3.blend", blend) > 0) {
            setenv("DW3_BLEND", blend, 1);
        }
    }

    {
        char lp[640];
        snprintf(lp, sizeof(lp), "%s/logs/game.log", base);
        FILE *lf = freopen(lp, "a", stdout);
        if (lf) {
            setvbuf(lf, NULL, _IOLBF, 0);
            dup2(fileno(lf), STDERR_FILENO);
        }
    }

    char *game_argv[] = {
        "dw2003",
        "--config", "./settings.json",
        "--window",
        "--fullscreen",
        "--watchdog", "0",
        NULL
    };
    {
        int result = dw3_game_main(7, game_argv);
        /* Normal game exit also closes the Java WebSocket/UDP workers. If Android
         * force-stops the process, the relay's heartbeat timeout performs cleanup. */
        dw3_mp_transport_stop();
        return result;
    }
}
