/*
 * QEMU : le son de Korin OS (-audiodev korin), par AudioKit.
 *
 * AudioKit est le seul chemin des programmes de Korin vers le son : un flux de lecture (ak_open) auprès du service
 * sound, qui mélange et choisit la sortie. Le flux est ouvert à la fréquence et au nombre de canaux de la voix de
 * QEMU, en 16 bits signés (AudioKit convertit vers le s16 stéréo 44,1 kHz de sound) ; ak_write n'attend jamais : il
 * prend ce qui tient, QEMU garde le reste pour le tour suivant (audio_generic_run_buffer_out). La capture
 * (ak_rec_open, micro) est en s16 stéréo 44,1 kHz ; sans micro (sous QEMU, ou une machine sans entrée), du
 * silence au rythme de l'horloge, comme -audiodev none : hda-duplex a toujours sa voix d'entrée.
 *
 * Copyright (c) 2026 Stéphane Wegener and the Korin OS contributors.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "qemu/module.h"
#include "qemu/audio.h"
#include "qapi/error.h"

#define AUDIO_CAP "korin"
#include "audio_int.h"

#include <audiokit_abi.h>

/* l'avance du flux, en octets (ak_latency : 4096 à 65536) : ≈ 90 ms à 44,1 kHz stéréo ; QEMU sous TCG a des à-coups */
#define KORIN_LATENCY 16384

typedef struct KorinVoiceOut {
    HWVoiceOut hw;
    long stream;
} KorinVoiceOut;

typedef struct KorinVoiceIn {
    HWVoiceIn hw;
    long rec;
    RateCtl rate;
} KorinVoiceIn;

static size_t korin_write(HWVoiceOut *hw, void *buf, size_t len)
{
    KorinVoiceOut *v = (KorinVoiceOut *)hw;
    long n;

    if (v->stream < 0) {
        return len;
    }
    n = ak_write(v->stream, (long)buf, (long)len);
    return n > 0 ? (size_t)n : 0;
}

static int korin_init_out(HWVoiceOut *hw, struct audsettings *as, void *drv_opaque)
{
    KorinVoiceOut *v = (KorinVoiceOut *)hw;
    struct audsettings obt = *as;

    obt.fmt = AUDIO_FORMAT_S16;
    obt.nchannels = MIN(MAX(as->nchannels, 1), 2);
    obt.endianness = 0;
    v->stream = ak_open(obt.freq, obt.nchannels, 16, 0);
    if (v->stream < 0) {
        /* (une fréquence que sound refuse : 44,1 kHz stéréo, son format) */
        obt.freq = 44100;
        obt.nchannels = 2;
        v->stream = ak_open(44100, 2, 16, 0);
    }
    if (v->stream < 0) {
        dolog("ak_open : erreur %ld\n", v->stream);
        return -1;
    }
    ak_latency(v->stream, KORIN_LATENCY);
    audio_pcm_init_info(&hw->info, &obt);
    hw->samples = 1024;
    return 0;
}

static void korin_fini_out(HWVoiceOut *hw)
{
    KorinVoiceOut *v = (KorinVoiceOut *)hw;

    if (v->stream >= 0) {
        ak_close(v->stream);
        v->stream = -1;
    }
}

static void korin_enable_out(HWVoiceOut *hw, bool enable)
{
}

static int korin_init_in(HWVoiceIn *hw, struct audsettings *as, void *drv_opaque)
{
    KorinVoiceIn *v = (KorinVoiceIn *)hw;
    struct audsettings obt = {
        .freq = 44100,
        .nchannels = 2,
        .fmt = AUDIO_FORMAT_S16,
        .endianness = 0,
    };

    audio_pcm_init_info(&hw->info, &obt);
    hw->samples = 1024;
    v->rec = -1;
    audio_rate_start(&v->rate);
    return 0;
}

static void korin_fini_in(HWVoiceIn *hw)
{
    KorinVoiceIn *v = (KorinVoiceIn *)hw;

    if (v->rec >= 0) {
        ak_rec_close(v->rec);
        v->rec = -1;
    }
}

static size_t korin_read(HWVoiceIn *hw, void *buf, size_t size)
{
    KorinVoiceIn *v = (KorinVoiceIn *)hw;
    int64_t bytes;
    long n;

    if (v->rec >= 0) {
        n = ak_rec_read(v->rec, (long)buf, (long)(size - size % hw->info.bytes_per_frame));
        return n > 0 ? (size_t)n : 0;
    }
    bytes = audio_rate_get_bytes(&v->rate, &hw->info, size);
    audio_pcm_info_clear_buf(&hw->info, buf, bytes / hw->info.bytes_per_frame);
    return bytes;
}

static void korin_enable_in(HWVoiceIn *hw, bool enable)
{
    KorinVoiceIn *v = (KorinVoiceIn *)hw;

    /* le micro n'est pris que pendant que l'invité enregistre */
    if (enable && v->rec < 0) {
        v->rec = ak_rec_open(0);
        if (v->rec < 0) {
            v->rec = -1;
        }
    } else if (!enable && v->rec >= 0) {
        ak_rec_close(v->rec);
        v->rec = -1;
    }
    if (enable) {
        audio_rate_start(&v->rate);
    }
}

static void *korin_audio_init(Audiodev *dev, Error **errp)
{
    assert(dev->driver == AUDIODEV_DRIVER_KORIN);
    if (!audiokit_kit_open()) {
        error_setg(errp, "korin: AudioKit absent (/lib/audiokit.so)");
        return NULL;
    }
    return dev;
}

static void korin_audio_fini(void *opaque)
{
}

static struct audio_pcm_ops korin_pcm_ops = {
    .init_out = korin_init_out,
    .fini_out = korin_fini_out,
    .write = korin_write,
    .buffer_get_free = audio_generic_buffer_get_free,
    .run_buffer_out = audio_generic_run_buffer_out,
    .enable_out = korin_enable_out,

    .init_in = korin_init_in,
    .fini_in = korin_fini_in,
    .read = korin_read,
    .run_buffer_in = audio_generic_run_buffer_in,
    .enable_in = korin_enable_in,
};

static struct audio_driver korin_audio_driver = {
    .name = "korin",
    .init = korin_audio_init,
    .fini = korin_audio_fini,
    .pcm_ops = &korin_pcm_ops,
    .max_voices_out = INT_MAX,
    .max_voices_in = 1,
    .voice_size_out = sizeof(KorinVoiceOut),
    .voice_size_in = sizeof(KorinVoiceIn),
};

static void register_audio_korin(void)
{
    audio_driver_register(&korin_audio_driver);
}
type_init(register_audio_korin);
