// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// Puente Java <-> motor Mosbit
#include <jni.h>
#include <atomic>
#include "mosbit/mosbit_engine.h"

namespace mosbit { Engine& global(){ static Engine e; return e; } }
static std::atomic<bool> g_solo_audio{true};

extern "C" int mosbit_solo_audio(void) { return g_solo_audio.load() ? 1 : 0; }

extern "C" JNIEXPORT void JNICALL Java_com_metallic_chiaki_lib_ChiakiNative_mosbitSetParams(JNIEnv*, jclass,
        jboolean enabled, jfloat pasos, jfloat alcance, jfloat balas, jfloat juego)
{
    auto& p = mosbit::global().params;
    p.pasos.store(pasos); p.alcance.store(alcance); p.balas.store(balas); p.juego.store(juego);
    p.enabled.store(enabled == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL Java_com_metallic_chiaki_lib_ChiakiNative_mosbitSetSoloAudio(JNIEnv*, jclass, jboolean solo)
{
    g_solo_audio.store(solo == JNI_TRUE);
}

extern "C" JNIEXPORT jint JNICALL Java_com_metallic_chiaki_lib_ChiakiNative_mosbitPasos(JNIEnv*, jclass)
{
    return mosbit::global().pasosDetectados.load();
}

extern "C" JNIEXPORT jfloat JNICALL Java_com_metallic_chiaki_lib_ChiakiNative_mosbitPicoDb(JNIEnv*, jclass)
{
    return mosbit::global().picoSalidaDb.load();
}
