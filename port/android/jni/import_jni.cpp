// The import screen's calls into setup/ (org.reg2.GameImport): port_Prepare's check and copy of the player's GTA2 into
// the game folder, its progress, cancelling it, and what the game folder holds.
#include "install.hpp"
#include "setup.hpp"
#include <jni.h>
#include <atomic>
#include <mutex>
#include <string>

namespace
{
std::mutex sMutex;
std::string sStatus; // under sMutex
std::atomic<float> sFraction{0.0f};
volatile bool sCancel;

void OnProgress(float fraction, const char* text)
{
    sFraction = fraction;
    std::lock_guard<std::mutex> lock(sMutex);
    sStatus = text ? text : "";
}

std::string Utf8(JNIEnv* pEnv, jstring s)
{
    if (!s)
    {
        return std::string();
    }
    const char* p = pEnv->GetStringUTFChars(s, NULL);
    std::string out = p ? p : "";
    pEnv->ReleaseStringUTFChars(s, p);
    return out;
}
} // namespace

extern "C" {

// Copies the game's data from source (a file or folder in the app's cache) into gameDir: NULL if it went well, else why not.
JNIEXPORT jstring JNICALL Java_org_reg2_GameImport_nativePrepare(JNIEnv* pEnv, jclass, jstring gameDir, jstring source)
{
    sCancel = false;
    sFraction = 0.0f;
    gPortPrepareHooks.mProgress = OnProgress;
    gPortPrepareHooks.mCancel = &sCancel;
    const std::string dir = Utf8(pEnv, gameDir), src = Utf8(pEnv, source);
    std::string error;
    const int code = port_Prepare(dir.c_str(), src.empty() ? NULL : src.c_str(), &error);
    gPortPrepareHooks.mProgress = NULL;
    gPortPrepareHooks.mCancel = NULL;
    if (code == 0)
    {
        return NULL;
    }
    return pEnv->NewStringUTF(error.empty() ? (sCancel ? "Cancelled." : "The copy failed.") : error.c_str());
}

JNIEXPORT void JNICALL Java_org_reg2_GameImport_nativeCancel(JNIEnv*, jclass)
{
    sCancel = true;
}

JNIEXPORT jfloat JNICALL Java_org_reg2_GameImport_nativeProgress(JNIEnv*, jclass)
{
    return sFraction;
}

JNIEXPORT jstring JNICALL Java_org_reg2_GameImport_nativeStatus(JNIEnv* pEnv, jclass)
{
    std::lock_guard<std::mutex> lock(sMutex);
    return pEnv->NewStringUTF(sStatus.c_str());
}

// What gameDir holds: {essential files missing, music tracks found, music tracks in all, intro movie 0 or 1}.
JNIEXPORT jintArray JNICALL Java_org_reg2_GameImport_nativeCheck(JNIEnv* pEnv, jclass, jstring gameDir)
{
    const setup::DataCheck check = setup::CheckGameData(setup::PathFromUtf8(Utf8(pEnv, gameDir)));
    const jint values[4] = {static_cast<jint>(check.mMissing.size()), check.mMusicFound, check.mMusicTotal, check.mMovie ? 1 : 0};
    jintArray out = pEnv->NewIntArray(4);
    if (out)
    {
        pEnv->SetIntArrayRegion(out, 0, 4, values);
    }
    return out;
}
}
