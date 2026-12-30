#include <jni.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "lumen_mobile.h"

#ifdef LUMEN_REAL_BLOOD
#define LUMEN_BACKEND_NAME "Blood 0.0.26 native (arm64-v8a)"
#define LM_THREAD_ENTER() blood_thread_enter()
#define LM_THREAD_LEAVE() blood_thread_leave()
#else
#define LUMEN_BACKEND_NAME "Blood ABI shim (x86_64 emulator)"
#define LM_THREAD_ENTER() ((void)0)
#define LM_THREAD_LEAVE() ((void)0)
#endif

static jstring bytes_to_jstring(JNIEnv *env, const uint8_t *buf, int32_t len) {
    if (!buf || len <= 0) {
        return (*env)->NewStringUTF(env, "");
    }
    char *tmp = (char *)malloc((size_t)len + 1);
    if (!tmp) return (*env)->NewStringUTF(env, "");
    memcpy(tmp, buf, (size_t)len);
    tmp[len] = '\0';
    jstring res = (*env)->NewStringUTF(env, tmp);
    free(tmp);
    return res;
}

static jstring call_string_fn_url(JNIEnv *env, jstring input, int is_host) {
    if (!input) return (*env)->NewStringUTF(env, "");
    const char *utf = (*env)->GetStringUTFChars(env, input, NULL);
    if (!utf) return (*env)->NewStringUTF(env, "");
    size_t in_len = strlen(utf);

    size_t cap = in_len + 128;
    if (cap < 256) cap = 256;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) {
        (*env)->ReleaseStringUTFChars(env, input, utf);
        return (*env)->NewStringUTF(env, "");
    }

    LM_THREAD_ENTER();
    int32_t rc = is_host
        ? lm_display_host((const uint8_t *)utf, in_len, out, cap)
        : lm_resolve_url((const uint8_t *)utf, in_len, out, cap);
    if (rc > (int32_t)cap && rc < 65536) {
        uint8_t *grown = (uint8_t *)realloc(out, (size_t)rc);
        if (grown) {
            out = grown;
            cap = (size_t)rc;
            rc = is_host
                ? lm_display_host((const uint8_t *)utf, in_len, out, cap)
                : lm_resolve_url((const uint8_t *)utf, in_len, out, cap);
        }
    }
    LM_THREAD_LEAVE();

    (*env)->ReleaseStringUTFChars(env, input, utf);
    jstring res = (rc >= 0 && rc <= (int32_t)cap)
        ? bytes_to_jstring(env, out, rc)
        : (*env)->NewStringUTF(env, "");
    free(out);
    return res;
}

JNIEXPORT jlong JNICALL
Java_dev_lumen_mobile_BloodCore_nativeCreate(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    LM_THREAD_ENTER();
    uint64_t h = lm_create();
    LM_THREAD_LEAVE();
    return (jlong)h;
}

JNIEXPORT void JNICALL
Java_dev_lumen_mobile_BloodCore_nativeDestroy(JNIEnv *env, jclass cls, jlong handle) {
    (void)env; (void)cls;
    if (handle == 0) return;
    LM_THREAD_ENTER();
    (void)lm_destroy((uint64_t)handle);
    LM_THREAD_LEAVE();
}

JNIEXPORT jstring JNICALL
Java_dev_lumen_mobile_BloodCore_nativeBackend(JNIEnv *env, jclass cls) {
    (void)cls;
    return (*env)->NewStringUTF(env, LUMEN_BACKEND_NAME);
}

JNIEXPORT jstring JNICALL
Java_dev_lumen_mobile_BloodCore_nativeSaveJson(JNIEnv *env, jclass cls, jlong handle) {
    (void)cls;
    if (handle == 0) return NULL;
    size_t cap = 4096;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) return NULL;

    LM_THREAD_ENTER();
    int32_t rc = lm_save_json((uint64_t)handle, out, cap);
    if (rc > (int32_t)cap && rc < 1024 * 1024) {
        uint8_t *grown = (uint8_t *)realloc(out, (size_t)rc);
        if (grown) {
            out = grown;
            cap = (size_t)rc;
            rc = lm_save_json((uint64_t)handle, out, cap);
        }
    }
    LM_THREAD_LEAVE();

    jstring res = (rc >= 0 && rc <= (int32_t)cap) ? bytes_to_jstring(env, out, rc) : NULL;
    free(out);
    return res;
}

JNIEXPORT jstring JNICALL
Java_dev_lumen_mobile_BloodCore_nativeResolveUrl(JNIEnv *env, jclass cls, jstring input) {
    (void)cls;
    return call_string_fn_url(env, input, 0);
}

JNIEXPORT jstring JNICALL
Java_dev_lumen_mobile_BloodCore_nativeDisplayHost(JNIEnv *env, jclass cls, jstring url) {
    (void)cls;
    return call_string_fn_url(env, url, 1);
}

JNIEXPORT jint JNICALL
Java_dev_lumen_mobile_BloodCore_nativeShouldBlock(JNIEnv *env, jclass cls, jlong handle, jstring url, jint mainFrame) {
    (void)cls;
    if (handle == 0 || !url) return 0;
    const char *utf = (*env)->GetStringUTFChars(env, url, NULL);
    if (!utf) return 0;
    size_t len = strlen(utf);
    LM_THREAD_ENTER();
    int32_t rc = lm_should_block((uint64_t)handle, (const uint8_t *)utf, len, (int32_t)mainFrame);
    LM_THREAD_LEAVE();
    (*env)->ReleaseStringUTFChars(env, url, utf);
    return rc == 1 ? 1 : 0;
}

JNIEXPORT jint JNICALL
Java_dev_lumen_mobile_BloodCore_nativeBlockedCount(JNIEnv *env, jclass cls, jlong handle) {
    (void)env; (void)cls;
    if (handle == 0) return 0;
    LM_THREAD_ENTER();
    int32_t count = lm_blocked_count((uint64_t)handle);
    LM_THREAD_LEAVE();
    return count < 0 ? 0 : count;
}

JNIEXPORT jstring JNICALL
Java_dev_lumen_mobile_BloodCore_nativeCosmeticCss(JNIEnv *env, jclass cls) {
    (void)cls;
    uint8_t buf[512];
    LM_THREAD_ENTER();
    int32_t rc = lm_cosmetic_css(buf, sizeof(buf));
    LM_THREAD_LEAVE();
    return (rc >= 0 && rc <= (int32_t)sizeof(buf))
        ? bytes_to_jstring(env, buf, rc)
        : (*env)->NewStringUTF(env, "");
}

JNIEXPORT jint JNICALL
Java_dev_lumen_mobile_BloodCore_nativeDispatch(JNIEnv *env, jclass cls, jlong handle, jint cmd,
                                               jlong argI64, jstring arg, jbyteArray outArr) {
    (void)cls;
    if (handle == 0) return LM_ERR_INVALID_HANDLE;

    const char *argUtf = NULL;
    size_t argLen = 0;
    if (arg) {
        argUtf = (*env)->GetStringUTFChars(env, arg, NULL);
        if (argUtf) argLen = strlen(argUtf);
    }

    jbyte *outPtr = NULL;
    jsize outLen = 0;
    if (outArr) {
        outLen = (*env)->GetArrayLength(env, outArr);
        outPtr = (*env)->GetByteArrayElements(env, outArr, NULL);
    }

    LM_THREAD_ENTER();
    int32_t rc = lm_dispatch((uint64_t)handle, (int32_t)cmd, (int64_t)argI64,
                             (const uint8_t *)argUtf, argLen,
                             (uint8_t *)outPtr, (size_t)outLen);
    LM_THREAD_LEAVE();

    if (outPtr) (*env)->ReleaseByteArrayElements(env, outArr, outPtr, 0);
    if (argUtf) (*env)->ReleaseStringUTFChars(env, arg, argUtf);
    return rc;
}

JNIEXPORT jint JNICALL
Java_dev_lumen_mobile_BloodCore_nativeSpringStep(JNIEnv *env, jclass cls,
                                                 jdouble pos, jdouble target, jdouble vel,
                                                 jdouble stiffness, jdouble damping, jdouble dt,
                                                 jdoubleArray outPair) {
    (void)cls;
    double np = pos, nv = vel;
    int32_t settled = lm_spring_step(pos, target, vel, stiffness, damping, dt, &np, &nv);
    if (outPair && (*env)->GetArrayLength(env, outPair) >= 2) {
        jdouble tmp[2] = {np, nv};
        (*env)->SetDoubleArrayRegion(env, outPair, 0, 2, tmp);
    }
    return settled;
}
