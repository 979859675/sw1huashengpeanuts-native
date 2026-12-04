// JNI bridge for dev.nxnative.android.TotkModBridge, compiled into libnxlaunch*.so.
// Uses weak host symbols so older or stripped libnxhost builds remain link-safe.
#include <jni.h>
#include <stddef.h>
#include <stdlib.h>
#include "../peanuts_local.h"

#pragma weak nxhost_totk_set_config
void nxhost_totk_set_config(int enabled, const char *prefs_dir);

#pragma weak nxhost_totk_set_flag
void nxhost_totk_set_flag(const char *key, const char *val);

#pragma weak nxhost_totk_state
int nxhost_totk_state(char *out, int cap);

#pragma weak nxhost_totk_action
int nxhost_totk_action(const char *cmd, const char *arg1, const char *arg2, int i1, int i2, int i3, char *out, int out_cap);

#pragma weak nxhost_totk_list
int nxhost_totk_list(const char *kind, const char *cat, char *out, int out_cap);

static jstring make_jstr(JNIEnv *env, const char *utf8) {
    if (!utf8 || !utf8[0]) return (*env)->NewStringUTF(env, "");
    size_t len = 0;
    while (utf8[len]) len++;
    size_t ucap = len * 2 + 2;
    jchar stack_u[1024] = {0};
    jchar *u = ucap <= 1024 ? stack_u : (jchar *)calloc(ucap, sizeof(jchar));
    if (!u) return (*env)->NewStringUTF(env, "");
    size_t n = pn_local_utf16(utf8, u, ucap);
    jstring js = (*env)->NewString(env, u, (jsize)n);
    if (u != stack_u) free(u);
    return js;
}

JNIEXPORT void JNICALL Java_dev_nxnative_android_TotkModBridge_nativeSetConfig(
        JNIEnv *env, jclass cls, jboolean enabled, jstring jdir) {
    (void)cls;
    if (!nxhost_totk_set_config) return;
    const char *dir = jdir ? (*env)->GetStringUTFChars(env, jdir, NULL) : NULL;
    nxhost_totk_set_config(enabled ? 1 : 0, dir ? dir : "");
    if (dir) (*env)->ReleaseStringUTFChars(env, jdir, dir);
}

JNIEXPORT void JNICALL Java_dev_nxnative_android_TotkModBridge_nativeSetFlag(
        JNIEnv *env, jclass cls, jstring jkey, jstring jval) {
    (void)cls;
    if (!nxhost_totk_set_flag || !jkey || !jval) return;
    const char *k = (*env)->GetStringUTFChars(env, jkey, NULL);
    const char *v = (*env)->GetStringUTFChars(env, jval, NULL);
    if (k && v) nxhost_totk_set_flag(k, v);
    if (k) (*env)->ReleaseStringUTFChars(env, jkey, k);
    if (v) (*env)->ReleaseStringUTFChars(env, jval, v);
}

JNIEXPORT jstring JNICALL Java_dev_nxnative_android_TotkModBridge_nativeState(JNIEnv *env, jclass cls) {
    (void)cls;
    if (!nxhost_totk_state) return (*env)->NewStringUTF(env, "");
    char buf[4096] = {0};
    nxhost_totk_state(buf, (int)sizeof buf);
    return make_jstr(env, buf);
}

JNIEXPORT jstring JNICALL Java_dev_nxnative_android_TotkModBridge_nativeAction(
        JNIEnv *env, jclass cls, jstring jcmd, jstring jarg1, jstring jarg2, jint i1, jint i2, jint i3) {
    (void)cls;
    if (!nxhost_totk_action || !jcmd) return (*env)->NewStringUTF(env, "");
    const char *cmd = (*env)->GetStringUTFChars(env, jcmd, NULL);
    const char *a1 = jarg1 ? (*env)->GetStringUTFChars(env, jarg1, NULL) : NULL;
    const char *a2 = jarg2 ? (*env)->GetStringUTFChars(env, jarg2, NULL) : NULL;
    char out[512] = {0};
    if (cmd) nxhost_totk_action(cmd, a1 ? a1 : "", a2 ? a2 : "", (int)i1, (int)i2, (int)i3, out, (int)sizeof out);
    if (cmd) (*env)->ReleaseStringUTFChars(env, jcmd, cmd);
    if (a1) (*env)->ReleaseStringUTFChars(env, jarg1, a1);
    if (a2) (*env)->ReleaseStringUTFChars(env, jarg2, a2);
    return make_jstr(env, out);
}

JNIEXPORT jstring JNICALL Java_dev_nxnative_android_TotkModBridge_nativeList(
        JNIEnv *env, jclass cls, jstring jkind, jstring jcat) {
    (void)cls;
    if (!nxhost_totk_list || !jkind) return (*env)->NewStringUTF(env, "");
    const char *kind = (*env)->GetStringUTFChars(env, jkind, NULL);
    const char *cat = jcat ? (*env)->GetStringUTFChars(env, jcat, NULL) : NULL;
    char *buf = (char *)malloc(65536);
    if (!buf) {
        if (kind) (*env)->ReleaseStringUTFChars(env, jkind, kind);
        if (cat) (*env)->ReleaseStringUTFChars(env, jcat, cat);
        return (*env)->NewStringUTF(env, "");
    }
    buf[0] = 0;
    if (kind) nxhost_totk_list(kind, cat ? cat : "", buf, 65536);
    if (kind) (*env)->ReleaseStringUTFChars(env, jkind, kind);
    if (cat) (*env)->ReleaseStringUTFChars(env, jcat, cat);
    jstring res = make_jstr(env, buf);
    free(buf);
    return res;
}
