#include "ps2/audio/Ps2UserMusic.h"

#ifdef PS2_PLATFORM

#include "ps2/audio/Ps2MusicStream.h"
#include "ps2/audio/Ps2StreamFile.h"
#include "ps2/system/Ps2ThreadPriority.h"
#include "platform/Log.h"

#ifndef NO_SOUND

#include <audsrv.h>
#include <delaythread.h>
#include <kernel.h>
#include <mad.h>

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
constexpr int kSampleRate = 44100;
constexpr int kChannels = 2;
constexpr int kBits = 16;
constexpr int kBlockFrames = 1024;
constexpr int kWriteChunkBytes = 2048;
// Keep just a couple of decoded blocks in the audsrv ring so pause/seek stay
// responsive while still leaving enough headroom to avoid underruns.
constexpr int kMaxQueuedBytes = 8192;
constexpr int kRingPollDelayUs = 4000;
constexpr int kPausePollDelayUs = 5000;
constexpr int kThreadPriority = Ps2ThreadPriority::kMusicStream;
constexpr int kThreadStackBytes = 32 * 1024;

struct UserTrackInfo
{
    bool wav = false;
    unsigned int dataStart = 0;
    unsigned int dataBytes = 0;
    unsigned int sampleRate = 0;
    int channels = 0;
    int bits = 0;
    int frameBytes = 0;
    unsigned int durationMs = 0;
};

alignas(16) unsigned char s_threadStack[kThreadStackBytes];
// Static so the read/decoder buffers stay off the 32 KB thread stack.
alignas(64) short s_pcmOut[kBlockFrames * 2];
alignas(16) unsigned char s_madIn[16 * 1024 + MAD_BUFFER_GUARD];
alignas(16) unsigned char s_wavBuf[4096];
short s_outL[kBlockFrames];
short s_outR[kBlockFrames];

Ps2StreamFile s_streamFile;
UserTrackInfo s_info;
std::string s_path;

volatile bool s_active = false;
volatile bool s_paused = false;
volatile bool s_finished = false;
volatile bool s_stopRequested = false;
volatile bool s_seekPending = false;
volatile bool s_draining = false;
volatile bool s_pauseRequested = false;
volatile unsigned int s_seekTargetMs = 0;
volatile unsigned int s_baseMs = 0;
volatile unsigned int s_outFrames = 0;
volatile unsigned int s_durationMs = 0;
volatile float s_playerVolume = 0.8f;
volatile float s_busVolume = 1.0f;
volatile int s_ringCapacity = 0;
int s_threadId = -1;
int s_doneSema = -1;

// MP3 decode state (libmad).
mad_stream s_ms;
mad_frame s_mf;
mad_synth s_my;
bool s_madOpen = false;
bool s_madEof = false;
unsigned int s_madInLen = 0;
unsigned int s_mp3Left = 0;

// WAV byte stream state.
unsigned int s_wavPos = 0;
unsigned int s_wavLen = 0;
unsigned int s_wavLeft = 0;
int s_wavBits = 16;
int s_wavChannels = 2;
int s_wavFrameBytes = 4;
unsigned int s_wavStep = 65536;

// Shared nearest-neighbour resampler (same curve as OCH-EX).
short s_srcL[1152];
short s_srcR[1152];
int s_srcLen = 0;
int s_srcAt = 0;
unsigned int s_srcStep = 65536;
unsigned int s_resAcc = 0;
short s_resL = 0;
short s_resR = 0;
bool s_resHave = false;
volatile bool s_srcEof = false;
volatile bool s_wavEof = false;

float clamp01(float value)
{
    if (value < 0.0f) return 0.0f;
    if (value > 1.0f) return 1.0f;
    return value;
}

float effectiveVolume()
{
    return clamp01(s_playerVolume) * clamp01(s_busVolume);
}

void applyOutputVolume()
{
    audsrv_set_volume(static_cast<int>(effectiveVolume() * MAX_VOLUME + 0.5f));
}

bool configurePcmOutput()
{
    audsrv_fmt_t format{};
    format.bits = kBits;
    format.freq = kSampleRate;
    format.channels = kChannels;

    audsrv_stop_audio();
    const int result = audsrv_set_format(&format);
    if (result != 0)
    {
        MC_LOG_WARN("audio", "[PS2U] unsupported PCM stream rate=%d channels=%d err=%d %s\n",
                    kSampleRate, kChannels, result, audsrv_get_error_string());
        return false;
    }
    applyOutputVolume();
    const int available = audsrv_available();
    const int queued = audsrv_queued();
    if (available > 0 && queued >= 0)
        s_ringCapacity = available + queued;
    else if (available > 0)
        s_ringCapacity = available;
    return true;
}

unsigned short rdLe16(const unsigned char *p)
{
    return static_cast<unsigned short>(p[0] | (p[1] << 8));
}

unsigned int rdLe32(const unsigned char *p)
{
    return static_cast<unsigned int>(p[0]) |
           (static_cast<unsigned int>(p[1]) << 8) |
           (static_cast<unsigned int>(p[2]) << 16) |
           (static_cast<unsigned int>(p[3]) << 24);
}

bool readAt(int fd, long off, void *dst, int n)
{
    if (::lseek(fd, static_cast<off_t>(off), SEEK_SET) != static_cast<off_t>(off))
        return false;
    unsigned char *out = static_cast<unsigned char *>(dst);
    int remaining = n;
    while (remaining > 0)
    {
        const int got = static_cast<int>(::read(fd, out, static_cast<std::size_t>(remaining)));
        if (got <= 0)
            return false;
        out += got;
        remaining -= got;
    }
    return true;
}

bool probeWavFd(int fd, long fileSize, UserTrackInfo &info)
{
    unsigned char hdr[12];
    if (fileSize < 44 || !readAt(fd, 0, hdr, 12) ||
        std::memcmp(hdr, "RIFF", 4) != 0 || std::memcmp(hdr + 8, "WAVE", 4) != 0)
        return false;

    bool haveFmt = false;
    bool haveData = false;
    int channels = 0;
    int bits = 0;
    int blockAlign = 0;
    unsigned int rate = 0;
    unsigned int dataStart = 0;
    unsigned int dataBytes = 0;
    long cursor = 12;
    while (cursor + 8 <= fileSize)
    {
        unsigned char ch[8];
        if (!readAt(fd, cursor, ch, 8))
            break;
        const unsigned int sz = rdLe32(ch + 4);
        const long payload = cursor + 8;
        if (std::memcmp(ch, "fmt ", 4) == 0)
        {
            unsigned char fmt[16];
            if (sz < 16 || payload + 16 > fileSize || !readAt(fd, payload, fmt, 16))
                return false;
            const int enc = rdLe16(fmt);
            channels = rdLe16(fmt + 2);
            rate = rdLe32(fmt + 4);
            blockAlign = rdLe16(fmt + 12);
            bits = rdLe16(fmt + 14);
            if (enc != 1 || (channels != 1 && channels != 2) ||
                (bits != 8 && bits != 16) || rate < 4000 || rate > 96000)
                return false;
            if (blockAlign != channels * (bits / 8))
                return false;
            haveFmt = true;
        }
        else if (std::memcmp(ch, "data", 4) == 0)
        {
            if (payload > fileSize)
                return false;
            dataStart = static_cast<unsigned int>(payload);
            const unsigned int avail = static_cast<unsigned int>(fileSize - payload);
            dataBytes = sz < avail ? sz : avail;
            haveData = dataBytes > 0;
        }
        if (haveFmt && haveData)
            break;
        const long next = payload + static_cast<long>(sz) + static_cast<long>(sz & 1u);
        if (next <= cursor)
            break;
        cursor = next;
    }
    if (!haveFmt || !haveData)
        return false;
    info.wav = true;
    info.dataStart = dataStart;
    info.dataBytes = dataBytes;
    info.sampleRate = rate;
    info.channels = channels;
    info.bits = bits;
    info.frameBytes = blockAlign;
    const unsigned long long ms = static_cast<unsigned long long>(dataBytes) * 1000ull /
        (static_cast<unsigned long long>(rate) * static_cast<unsigned int>(blockAlign));
    info.durationMs = ms > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<unsigned int>(ms);
    return info.durationMs > 0;
}

bool probeMp3Fd(int fd, long fileSize, UserTrackInfo &info)
{
    unsigned int start = 0;
    unsigned char id3[10];
    if (fileSize >= 10 && readAt(fd, 0, id3, 10) && std::memcmp(id3, "ID3", 3) == 0)
    {
        const unsigned int tagSize = (static_cast<unsigned int>(id3[6] & 0x7F) << 21) |
                                     (static_cast<unsigned int>(id3[7] & 0x7F) << 14) |
                                     (static_cast<unsigned int>(id3[8] & 0x7F) << 7) |
                                     (static_cast<unsigned int>(id3[9] & 0x7F));
        start = 10 + tagSize;
        if (id3[5] & 0x10)
            start += 10;
        if (start >= static_cast<unsigned int>(fileSize))
            return false;
    }
    static const int kBitM1L3[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
    static const int kBitM2L3[16] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 };
    static const int kRateM1[4] = { 44100, 48000, 32000, 0 };
    static const int kRateM2[4] = { 22050, 24000, 16000, 0 };
    static const int kRateM25[4] = { 11025, 12000, 8000, 0 };
    unsigned char buf[4096];
    const long rem = fileSize - static_cast<long>(start);
    const int want = rem < static_cast<long>(sizeof(buf)) ? static_cast<int>(rem) : static_cast<int>(sizeof(buf));
    if (want < 4 || !readAt(fd, static_cast<long>(start), buf, want))
        return false;

    int bitrate = 0;
    int rate = 0;
    int channels = 2;
    unsigned int frameAt = 0;
    for (int i = 0; i + 3 < want; ++i)
    {
        if (buf[i] != 0xFF || (buf[i + 1] & 0xE0) != 0xE0)
            continue;
        const int ver = (buf[i + 1] >> 3) & 3;
        const int layer = (buf[i + 1] >> 1) & 3;
        if (ver == 1 || layer != 1)
            continue;
        const int brIdx = (buf[i + 2] >> 4) & 15;
        const int srIdx = (buf[i + 2] >> 2) & 3;
        if (brIdx == 0 || brIdx == 15 || srIdx == 3)
            continue;
        const int br = ver == 3 ? kBitM1L3[brIdx] : kBitM2L3[brIdx];
        const int sr = ver == 3 ? kRateM1[srIdx] : ver == 2 ? kRateM2[srIdx] : kRateM25[srIdx];
        if (br <= 0 || sr <= 0)
            continue;
        bitrate = br;
        rate = sr;
        channels = ((buf[i + 3] >> 6) & 3) == 3 ? 1 : 2;
        frameAt = static_cast<unsigned int>(i);
        break;
    }
    if (!bitrate || !rate)
        return false;
    const unsigned int dataStart = start + frameAt;
    const unsigned int dataBytes = static_cast<unsigned int>(static_cast<unsigned int>(fileSize) - dataStart);
    info.wav = false;
    info.dataStart = dataStart;
    info.dataBytes = dataBytes;
    info.sampleRate = static_cast<unsigned int>(rate);
    info.channels = channels;
    info.bits = 16;
    info.frameBytes = channels * 2;
    const unsigned long long ms = static_cast<unsigned long long>(dataBytes) * 8ull * 1000ull /
        (static_cast<unsigned long long>(bitrate) * 1000ull);
    info.durationMs = ms > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<unsigned int>(ms);
    return info.durationMs > 0;
}

bool probeUserMusicFd(int fd, long fileSize, UserTrackInfo &info)
{
    unsigned char magic[12];
    if (fileSize < 12 || !readAt(fd, 0, magic, 12))
        return false;
    if (std::memcmp(magic, "RIFF", 4) == 0 && std::memcmp(magic + 8, "WAVE", 4) == 0)
        return probeWavFd(fd, fileSize, info);
    return probeMp3Fd(fd, fileSize, info);
}

unsigned int readStreamBytes(unsigned char *dst, unsigned int n)
{
    unsigned int done = 0;
    while (done < n)
    {
        const int available = s_streamFile.fill();
        if (available <= 0)
            break;
        const unsigned int take = std::min<unsigned int>(static_cast<unsigned int>(available), n - done);
        std::memcpy(dst + done, s_streamFile.data(), take);
        s_streamFile.consume(static_cast<int>(take));
        done += take;
    }
    return done;
}

void resetResampler()
{
    s_srcLen = 0;
    s_srcAt = 0;
    s_srcStep = 65536;
    s_resAcc = 0;
    s_resL = 0;
    s_resR = 0;
    s_resHave = false;
    s_srcEof = false;
    s_wavEof = false;
    s_wavPos = 0;
    s_wavLen = 0;
    s_madInLen = 0;
    s_madEof = false;
}

bool mp3Fill()
{
    unsigned int keep = 0;
    if (s_ms.next_frame)
    {
        keep = static_cast<unsigned int>(s_ms.bufend - s_ms.next_frame);
        const unsigned int cap = static_cast<unsigned int>(sizeof(s_madIn)) - MAD_BUFFER_GUARD;
        if (keep > cap)
            keep = cap;
        if (keep > 0)
            std::memmove(s_madIn, s_ms.next_frame, keep);
    }
    if (s_madEof)
        return false;
    if (s_mp3Left == 0)
    {
        const unsigned int cap = static_cast<unsigned int>(sizeof(s_madIn)) - MAD_BUFFER_GUARD;
        if (keep > cap)
            keep = cap;
        std::memset(s_madIn + keep, 0, MAD_BUFFER_GUARD);
        s_madInLen = keep + MAD_BUFFER_GUARD;
        mad_stream_buffer(&s_ms, s_madIn, s_madInLen);
        s_madEof = true;
        return true;
    }

    const unsigned int cap = static_cast<unsigned int>(sizeof(s_madIn)) - MAD_BUFFER_GUARD;
    if (keep >= cap)
        keep = 0;
    const unsigned int want = std::min<unsigned int>(s_mp3Left, cap - keep);
    const unsigned int got = readStreamBytes(s_madIn + keep, want);
    if (got == 0)
    {
        s_mp3Left = 0;
        return mp3Fill();
    }
    s_mp3Left -= got;
    s_madInLen = keep + got;
    mad_stream_buffer(&s_ms, s_madIn, s_madInLen);
    return true;
}

bool readWavMore(unsigned int want)
{
    if (want == 0)
        return false;
    const unsigned int capped = std::min<unsigned int>(want, s_wavLeft);
    if (capped == 0)
        return false;
    const unsigned int got = readStreamBytes(s_wavBuf + s_wavLen, capped);
    if (got == 0)
    {
        s_wavLeft = 0;
        return false;
    }
    s_wavLen += got;
    s_wavLeft -= got;
    return true;
}

bool wavFetchSource(short &l, short &r)
{
    while (s_wavLen - s_wavPos < static_cast<unsigned int>(s_wavFrameBytes))
    {
        if (s_wavPos > 0)
        {
            if (s_wavPos < s_wavLen)
            {
                std::memmove(s_wavBuf, s_wavBuf + s_wavPos, s_wavLen - s_wavPos);
                s_wavLen -= s_wavPos;
            }
            else
            {
                s_wavLen = 0;
            }
            s_wavPos = 0;
        }
        const unsigned int space = static_cast<unsigned int>(sizeof(s_wavBuf)) - s_wavLen;
        if (space < static_cast<unsigned int>(s_wavFrameBytes) || s_wavLeft == 0)
        {
            if (s_wavLeft == 0 && s_wavLen - s_wavPos < static_cast<unsigned int>(s_wavFrameBytes))
            {
                s_wavEof = true;
                return false;
            }
            if (space < static_cast<unsigned int>(s_wavFrameBytes))
                return false;
        }
        if (!readWavMore(static_cast<unsigned int>(sizeof(s_wavBuf)) - s_wavLen))
        {
            s_wavEof = true;
            return false;
        }
    }
    const unsigned char *p = s_wavBuf + s_wavPos;
    if (s_wavBits == 8)
    {
        const int lv = (static_cast<int>(p[0]) - 128) << 8;
        const int rv = s_wavChannels == 2 ? ((static_cast<int>(p[1]) - 128) << 8) : lv;
        l = static_cast<short>(lv);
        r = static_cast<short>(rv);
    }
    else
    {
        l = static_cast<short>(p[0] | (p[1] << 8));
        if (s_wavChannels == 2)
            r = static_cast<short>(p[2] | (p[3] << 8));
        else
            r = l;
    }
    s_wavPos += static_cast<unsigned int>(s_wavFrameBytes);
    s_srcStep = s_wavStep;
    return true;
}

short madToS16(mad_fixed_t v)
{
    v += 1L << (MAD_F_FRACBITS - 16);
    if (v >= MAD_F_ONE)
        v = MAD_F_ONE - 1;
    if (v < -MAD_F_ONE)
        v = -MAD_F_ONE;
    return static_cast<short>(v >> (MAD_F_FRACBITS + 1 - 16));
}

bool mp3FetchSource(short &l, short &r)
{
    int stuck = 0;
    while (s_srcAt >= s_srcLen)
    {
        if (!s_madOpen)
            return false;
        if (mad_frame_decode(&s_mf, &s_ms) != 0)
        {
            if (s_ms.error == MAD_ERROR_BUFLEN || s_ms.error == MAD_ERROR_BUFPTR)
            {
                const bool filled = mp3Fill();
                if (!filled)
                {
                    if (s_madEof)
                        s_srcEof = true;
                    return false;
                }
                if (++stuck > 64)
                    return false;
                continue;
            }
            if (MAD_RECOVERABLE(s_ms.error))
                continue;
            s_srcEof = true;
            return false;
        }
        stuck = 0;
        mad_synth_frame(&s_my, &s_mf);
        const int len = static_cast<int>(s_my.pcm.length);
        if (len <= 0)
            continue;
        const int ch = s_my.pcm.channels > 1 ? 1 : 0;
        for (int i = 0; i < len && i < 1152; ++i)
        {
            s_srcL[i] = madToS16(s_my.pcm.samples[0][i]);
            s_srcR[i] = madToS16(s_my.pcm.samples[ch][i]);
        }
        s_srcLen = len < 1152 ? len : 1152;
        s_srcAt = 0;
        const unsigned int rate = s_my.pcm.samplerate ? s_my.pcm.samplerate : 44100u;
        unsigned int step = static_cast<unsigned int>((static_cast<unsigned long long>(rate) << 16) / 44100ull);
        if (step < 1)
            step = 1;
        s_srcStep = step;
    }
    l = s_srcL[s_srcAt];
    r = s_srcR[s_srcAt];
    s_srcAt++;
    return true;
}

bool fetchSource(short &l, short &r)
{
    return s_info.wav ? wavFetchSource(l, r) : mp3FetchSource(l, r);
}

int musicDecode(short *outL, short *outR, int n)
{
    int have = 0;
    while (have < n)
    {
        if (!s_resHave)
        {
            short l, r;
            if (!fetchSource(l, r))
                break;
            s_resL = l;
            s_resR = r;
            s_resHave = true;
        }
        outL[have] = s_resL;
        outR[have] = s_resR;
        have++;
        s_resAcc += s_srcStep;
        while (s_resAcc >= 65536)
        {
            short l, r;
            if (!fetchSource(l, r))
            {
                s_resHave = false;
                s_resAcc = 0;
                break;
            }
            s_resL = l;
            s_resR = r;
            s_resAcc -= 65536;
        }
    }
    return have;
}

void resetDecoder(unsigned int remainingBytes)
{
    if (s_madOpen)
    {
        mad_synth_finish(&s_my);
        mad_frame_finish(&s_mf);
        mad_stream_finish(&s_ms);
        s_madOpen = false;
    }
    resetResampler();
    s_wavBits = s_info.bits;
    s_wavChannels = s_info.channels;
    s_wavFrameBytes = s_info.frameBytes;
    s_wavLeft = remainingBytes;
    s_mp3Left = remainingBytes;
    if (s_info.wav)
    {
        s_wavStep = static_cast<unsigned int>(
            (static_cast<unsigned long long>(s_info.sampleRate) << 16) / 44100ull);
        if (s_wavStep < 1)
            s_wavStep = 1;
        s_srcStep = s_wavStep;
    }
    else
    {
        mad_stream_init(&s_ms);
        mad_frame_init(&s_mf);
        mad_synth_init(&s_my);
        s_madOpen = true;
        if (s_mp3Left > 0)
            mp3Fill();
    }
}

bool feedPcm(const short *samples, int frames)
{
    const unsigned char *bytes = reinterpret_cast<const unsigned char *>(samples);
    int remaining = frames * kChannels * static_cast<int>(sizeof(short));
    while (remaining > 0 && !s_stopRequested)
    {
        if (s_seekPending)
            return false;
        const int piece = std::min(remaining, kWriteChunkBytes);
        const int available = audsrv_available();
        if (available < 0)
            return false;
        if (available < piece)
        {
            DelayThread(kRingPollDelayUs);
            continue;
        }
        const int sent = audsrv_play_audio(
            reinterpret_cast<const char *>(bytes), std::min(remaining, available));
        if (sent < 0)
            return false;
        if (sent == 0)
        {
            DelayThread(kRingPollDelayUs);
            continue;
        }
        bytes += sent;
        remaining -= sent;
    }
    return remaining <= 0 && !s_stopRequested;
}

void applySeek()
{
    unsigned int target = s_seekTargetMs;
    if (s_durationMs && target > s_durationMs)
        target = s_durationMs;

    unsigned int byteOffset = 0;
    if (s_info.wav)
    {
        const unsigned long long frames =
            static_cast<unsigned long long>(target) * static_cast<unsigned int>(s_info.sampleRate) / 1000ull;
        unsigned long long off = frames * static_cast<unsigned long long>(s_info.frameBytes);
        if (off > s_info.dataBytes)
            off = s_info.dataBytes;
        byteOffset = static_cast<unsigned int>(off);
        if (s_info.frameBytes > 0)
            byteOffset -= byteOffset % static_cast<unsigned int>(s_info.frameBytes);
    }
    else if (s_durationMs)
    {
        byteOffset = static_cast<unsigned int>(
            (static_cast<unsigned long long>(s_info.dataBytes) * target) / s_durationMs);
        if (byteOffset > s_info.dataBytes)
            byteOffset = s_info.dataBytes;
    }

    if (s_streamFile.seek(static_cast<long>(s_info.dataStart + byteOffset)))
        resetDecoder(s_info.dataBytes - byteOffset);
    s_baseMs = target;
    s_outFrames = 0;
    s_finished = false;
    s_draining = false;
    s_seekPending = false;
    configurePcmOutput();
}

bool decoderEof()
{
    return s_info.wav ? (s_wavEof && !s_resHave) : (s_srcEof && !s_resHave);
}

void userMusicThread(void *)
{
    bool opened = s_streamFile.open(s_path.c_str()) &&
                  s_streamFile.seek(static_cast<long>(s_info.dataStart));
    if (!opened)
    {
        MC_LOG_WARN("audio", "[PS2U] could not open %s\n", s_path.c_str());
        s_finished = true;
    }
    else
    {
        resetDecoder(s_info.dataBytes);
    }

    while (!s_stopRequested)
    {
        if (!opened)
        {
            DelayThread(kPausePollDelayUs);
            continue;
        }
        if (s_seekPending)
        {
            applySeek();
            continue;
        }
        if (s_pauseRequested)
        {
            DelayThread(kPausePollDelayUs);
            continue;
        }
        if (s_finished)
        {
            DelayThread(kPausePollDelayUs);
            continue;
        }
        if (s_draining)
        {
            const int available = audsrv_available();
            if (s_ringCapacity <= 0 || available >= s_ringCapacity)
            {
                s_draining = false;
                s_finished = true;
            }
            else
            {
                DelayThread(kRingPollDelayUs);
            }
            continue;
        }

        const int got = musicDecode(s_outL, s_outR, kBlockFrames);
        if (got > 0)
        {
            for (int i = 0; i < got; ++i)
            {
                s_pcmOut[2 * i] = s_outL[i];
                s_pcmOut[2 * i + 1] = s_outR[i];
            }
            if (feedPcm(s_pcmOut, got) && !s_seekPending)
                s_outFrames += static_cast<unsigned int>(got);
        }
        if (got < kBlockFrames)
        {
            if (decoderEof())
            {
                if (got == 0)
                {
                    s_finished = true;
                }
                else
                {
                    if (s_ringCapacity > 0)
                        s_draining = true;
                    else
                        s_finished = true;
                }
            }
            else if (got == 0)
            {
                DelayThread(1000);
            }
        }
    }

    if (s_madOpen)
    {
        mad_synth_finish(&s_my);
        mad_frame_finish(&s_mf);
        mad_stream_finish(&s_ms);
        s_madOpen = false;
    }
    s_streamFile.close();
    audsrv_stop_audio();
    s_active = false;
    if (s_doneSema >= 0)
        SignalSema(s_doneSema);
    ExitThread();
}
} // namespace

namespace Ps2UserMusic
{
bool play(const char *path)
{
    if (path == nullptr || path[0] == '\0')
        return false;

    const int fd = ::open(path, O_RDONLY);
    if (fd < 0)
        return false;
    const long fileSize = ::lseek(fd, 0, SEEK_END);
    if (fileSize <= 12)
    {
        ::close(fd);
        return false;
    }
    UserTrackInfo info;
    if (!probeUserMusicFd(fd, fileSize, info))
    {
        ::close(fd);
        return false;
    }
    ::close(fd);

    stop();

    // The game's own background stream shares the audsrv PCM ring.
    Ps2MusicStream::stop();
    if (!configurePcmOutput())
        return false;

    s_info = info;
    s_path = path;
    s_durationMs = info.durationMs;
    s_baseMs = 0;
    s_outFrames = 0;
    s_pauseRequested = false;
    s_seekPending = false;
    s_seekTargetMs = 0;
    s_paused = false;
    s_finished = false;
    s_draining = false;
    s_stopRequested = false;
    s_active = true;

    ee_sema_t semaphore{};
    semaphore.init_count = 0;
    semaphore.max_count = 1;
    semaphore.option = 0;
    s_doneSema = CreateSema(&semaphore);
    if (s_doneSema < 0)
    {
        s_active = false;
        return false;
    }

    ee_thread_t thread{};
    thread.func = reinterpret_cast<void *>(userMusicThread);
    thread.stack = s_threadStack;
    thread.stack_size = sizeof(s_threadStack);
    thread.gp_reg = _gp;
    thread.initial_priority = kThreadPriority;
    s_threadId = CreateThread(&thread);
    if (s_threadId < 0 || StartThread(s_threadId, nullptr) < 0)
    {
        if (s_threadId >= 0)
            DeleteThread(s_threadId);
        DeleteSema(s_doneSema);
        s_threadId = -1;
        s_doneSema = -1;
        s_active = false;
        return false;
    }
    MC_LOG_INFO("audio", "[PS2U] play %s (%s, %u ms)\n", path,
                info.wav ? "WAV" : "MP3", info.durationMs);
    return true;
}

void stop()
{
    if (s_threadId >= 0)
    {
        s_stopRequested = true;
        if (s_doneSema >= 0)
            WaitSema(s_doneSema);
        DeleteThread(s_threadId);
        if (s_doneSema >= 0)
            DeleteSema(s_doneSema);
        s_threadId = -1;
        s_doneSema = -1;
    }
    s_stopRequested = false;
    s_active = false;
    s_paused = false;
    s_pauseRequested = false;
    s_finished = false;
    s_seekPending = false;
    s_draining = false;
    s_seekTargetMs = 0;
    s_baseMs = 0;
    s_outFrames = 0;
    s_durationMs = 0;
    s_path.clear();
}

void pause(bool paused)
{
    if (!s_active)
        return;
    s_paused = paused;
    s_pauseRequested = paused;
}

bool active() { return s_active; }
bool paused() { return s_active && s_paused; }
bool finished() { return s_active && s_finished; }
bool playing() { return s_active && !s_paused && !s_finished; }

unsigned int positionMs()
{
    if (!s_active)
        return 0;
    unsigned int ms = s_baseMs +
        static_cast<unsigned int>((static_cast<unsigned long long>(s_outFrames) * 1000ull) / 44100ull);
    if (s_durationMs && ms > s_durationMs)
        ms = s_durationMs;
    return ms;
}

unsigned int durationMs() { return s_active ? s_durationMs : 0; }

void seekMs(unsigned int ms)
{
    if (!s_active)
        return;
    if (s_durationMs && ms > s_durationMs)
        ms = s_durationMs;
    s_seekTargetMs = ms;
    s_baseMs = ms;
    s_outFrames = 0;
    s_finished = false;
    s_draining = false;
    s_seekPending = true;
}

void setVolume(float volume)
{
    s_playerVolume = clamp01(volume);
    if (s_active)
        applyOutputVolume();
}

float getVolume() { return s_playerVolume; }

void setBusVolume(float volume)
{
    s_busVolume = clamp01(volume);
    if (s_active)
        applyOutputVolume();
}

float getBusVolume() { return s_busVolume; }
} // namespace Ps2UserMusic

#else // NO_SOUND

namespace Ps2UserMusic
{
bool play(const char *) { return false; }
void stop() {}
void pause(bool) {}
bool active() { return false; }
bool paused() { return false; }
bool finished() { return false; }
bool playing() { return false; }
unsigned int positionMs() { return 0; }
unsigned int durationMs() { return 0; }
void seekMs(unsigned int) {}
void setVolume(float) {}
float getVolume() { return 0.0f; }
void setBusVolume(float) {}
float getBusVolume() { return 0.0f; }
}

#endif // NO_SOUND

#endif // PS2_PLATFORM
