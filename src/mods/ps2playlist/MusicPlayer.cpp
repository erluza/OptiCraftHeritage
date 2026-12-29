#ifdef PS2_PLATFORM

#include "mods/ps2playlist/MusicPlayer.h"

#include "client/Minecraft.h"
#include "net/minecraft/src/SoundManager.h"
#include "platform/PlatformCompat.h"
#include "platform/Storage.h"
#include "ps2/audio/Ps2UserMusic.h"
#include "ps2/storage/assets/Ps2Assets.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <vector>

namespace
{
struct Track
{
    char file[96];
    char label[96];
};

enum
{
    LOOP_OFF = 0,
    LOOP_PLAYLIST = 1,
    LOOP_SONG = 2
};

Minecraft *s_mc = nullptr;
std::vector<Track> s_tracks;
std::vector<unsigned char> s_played;
int s_selected = 0;
int s_current = -1;
char s_currentFile[96] = "";
char s_savedTrack[96] = "";
int s_loopMode = LOOP_PLAYLIST;
bool s_shuffle = false;
int s_volume = 8;
bool s_configLoaded = false;
bool s_openedDirect = false;
bool s_endHandled = false;
char s_notice[96] = "";
unsigned long long s_noticeAt = 0;

unsigned long long nowMs()
{
    return PlatformCompat::getMonotonicMicros() / 1000ull;
}

void setNotice(const char *msg)
{
    std::snprintf(s_notice, sizeof(s_notice), "%.95s", msg ? msg : "");
    s_noticeAt = nowMs();
}

bool hasSuffix(const char *s, const char *suf)
{
    const std::size_t a = std::strlen(s);
    const std::size_t b = std::strlen(suf);
    return a >= b && strcasecmp(s + a - b, suf) == 0;
}

std::string installFilePath(const char *name)
{
    return PlatformStorage::join(Ps2Assets::installDir(), name);
}

std::string musicDirectory()
{
    return PlatformStorage::join(Ps2Assets::installDir(), "music");
}

void configLoad()
{
    if (s_configLoaded)
        return;
    s_configLoaded = true;
    std::vector<unsigned char> bytes;
    if (PlatformStorage::readFile(installFilePath("musicplayer.cfg"), bytes) && !bytes.empty())
    {
        std::string content(bytes.begin(), bytes.end());
        std::size_t start = 0;
        while (start < content.size())
        {
            std::size_t end = content.find('\n', start);
            std::string line;
            if (end == std::string::npos)
            {
                line = content.substr(start);
                start = content.size();
            }
            else
            {
                line = content.substr(start, end - start);
                start = end + 1;
            }
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
                line.pop_back();
            const std::size_t eq = line.find('=');
            if (eq == std::string::npos)
                continue;
            const std::string key = line.substr(0, eq);
            const char *v = line.c_str() + eq + 1;
            while (*v == ' ' || *v == '\t')
                ++v;
            if (key == "loop")
            {
                int n = std::atoi(v);
                if (n < 0 || n > 2)
                    n = 0;
                s_loopMode = n;
            }
            else if (key == "shuffle")
            {
                s_shuffle = std::atoi(v) != 0;
            }
            else if (key == "volume")
            {
                int n = std::atoi(v);
                if (n < 0)
                    n = 0;
                if (n > 10)
                    n = 10;
                s_volume = n;
            }
            else if (key == "track")
            {
                std::snprintf(s_savedTrack, sizeof(s_savedTrack), "%.95s", v);
            }
        }
    }
    Ps2UserMusic::setVolume(static_cast<float>(s_volume) / 10.0f);
}

void configSave()
{
    char content[512];
    const int length = std::snprintf(content, sizeof(content),
        "loop=%d\nshuffle=%d\nvolume=%d\ntrack=%s\n",
        s_loopMode, s_shuffle ? 1 : 0, s_volume, s_savedTrack);
    if (length <= 0)
        return;
    const std::size_t size = static_cast<std::size_t>(length) < sizeof(content)
        ? static_cast<std::size_t>(length) : sizeof(content) - 1;
    PlatformStorage::writeFile(installFilePath("musicplayer.cfg"), content, size);
}

bool audioLooksSupported(const std::string &path, long fileSize)
{
    if (fileSize < 12)
        return false;
    unsigned char b[512];
    const std::size_t want = fileSize < static_cast<long>(sizeof(b))
        ? static_cast<std::size_t>(fileSize) : sizeof(b);
    if (!PlatformStorage::readFileRange(path, 0, b, want))
        return false;
    const int n = static_cast<int>(want);
    if (std::memcmp(b, "RIFF", 4) == 0 && std::memcmp(b + 8, "WAVE", 4) == 0)
        return true;
    if (std::memcmp(b, "ID3", 3) == 0)
        return true;
    for (int i = 0; i + 3 < n; ++i)
    {
        if (b[i] == 0xFF && (b[i + 1] & 0xE0) == 0xE0)
        {
            const int ver = (b[i + 1] >> 3) & 3;
            const int layer = (b[i + 1] >> 1) & 3;
            if (ver != 1 && layer == 1)
                return true;
        }
    }
    return false;
}

void trackLabelFromFile(const char *file, char *out, int cap)
{
    char base[96];
    std::size_t n = std::strlen(file);
    if (hasSuffix(file, ".mp3") || hasSuffix(file, ".wav"))
        n -= 4;
    if (n >= sizeof(base))
        n = sizeof(base) - 1;
    std::memcpy(base, file, n);
    base[n] = 0;
    for (std::size_t i = 0; base[i] && static_cast<int>(i) < cap - 1; ++i)
        out[i] = base[i] == '_' ? ' ' : base[i];
    out[n < static_cast<std::size_t>(cap - 1) ? n : static_cast<std::size_t>(cap - 1)] = 0;
    if (!out[0])
        std::snprintf(out, static_cast<std::size_t>(cap), "Track");
}

bool fileSafeForConfig(const char *file)
{
    if (!file || !file[0] || std::strlen(file) >= 96)
        return false;
    for (const char *p = file; *p; ++p)
    {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c < 32 || c == 127 || c == '/' || c == '\\')
            return false;
    }
    return true;
}

void findCurrentIndex()
{
    s_current = -1;
    if (!s_currentFile[0])
        return;
    for (int i = 0; i < static_cast<int>(s_tracks.size()); ++i)
    {
        if (strcasecmp(s_tracks[i].file, s_currentFile) == 0)
        {
            s_current = i;
            break;
        }
    }
}

bool playTrackInternal(int index, bool resetPlayed)
{
    if (index < 0 || index >= static_cast<int>(s_tracks.size()))
        return false;
    const std::string path = PlatformStorage::join(musicDirectory(), s_tracks[index].file);
    if (s_mc == nullptr || s_mc->sndManager == nullptr ||
        !s_mc->sndManager->playUserMusic(path))
    {
        setNotice("Could not play this track");
        return false;
    }
    s_current = index;
    s_selected = index;
    std::snprintf(s_currentFile, sizeof(s_currentFile), "%s", s_tracks[index].file);
    std::snprintf(s_savedTrack, sizeof(s_savedTrack), "%s", s_tracks[index].file);
    if (s_played.size() != s_tracks.size())
        s_played.assign(s_tracks.size(), 0);
    if (resetPlayed)
        std::fill(s_played.begin(), s_played.end(), 0);
    if (index < static_cast<int>(s_played.size()))
        s_played[index] = 1;
    s_endHandled = false;
    configSave();
    char msg[160];
    std::snprintf(msg, sizeof(msg), "Playing: %s", s_tracks[index].label);
    setNotice(msg);
    return true;
}

int randomOtherTrack(bool unplayedOnly)
{
    const int n = static_cast<int>(s_tracks.size());
    if (n <= 0)
        return -1;
    if (n == 1)
        return unplayedOnly && s_played.size() == 1 && s_played[0] ? -1 : 0;
    int candidates[256];
    int count = 0;
    if (static_cast<int>(s_played.size()) != n)
        s_played.assign(static_cast<std::size_t>(n), 0);
    for (int i = 0; i < n && count < 256; ++i)
    {
        if (i == s_current)
            continue;
        if (unplayedOnly && s_played[static_cast<std::size_t>(i)])
            continue;
        candidates[count++] = i;
    }
    if (count <= 0)
        return -1;
    return candidates[rand() % count];
}

int nextSequential(int from)
{
    const int n = static_cast<int>(s_tracks.size());
    if (n <= 0)
        return -1;
    if (from < 0)
        return s_selected >= 0 && s_selected < n ? s_selected : 0;
    return (from + 1) % n;
}

void handleTrackFinished()
{
    if (s_endHandled)
        return;
    if (s_tracks.empty())
    {
        s_endHandled = true;
        return;
    }
    if (s_loopMode == LOOP_SONG)
    {
        const int idx = s_current >= 0 ? s_current : s_selected;
        playTrackInternal(idx, false);
        return;
    }
    if (s_loopMode == LOOP_PLAYLIST)
    {
        int next;
        if (s_shuffle)
        {
            next = randomOtherTrack(false);
            if (next < 0)
                next = nextSequential(s_current);
        }
        else
        {
            next = nextSequential(s_current);
        }
        playTrackInternal(next, false);
        return;
    }
    // LOOP_OFF: play through the list once and stop at the end.
    int next = -1;
    if (s_shuffle)
    {
        next = randomOtherTrack(true);
    }
    else
    {
        const int cand = s_current + 1;
        if (s_current >= 0 && cand < static_cast<int>(s_tracks.size()))
            next = cand;
        else if (s_current < 0)
            next = s_selected;
    }
    if (next >= 0)
    {
        playTrackInternal(next, false);
    }
    else
    {
        s_endHandled = true;
        setNotice("Playlist finished");
    }
}
} // namespace

namespace MusicPlayer
{
void init(Minecraft *mc)
{
    s_mc = mc;
    configLoad();
}

void onModDisabled()
{
    Ps2UserMusic::stop();
}

void tick()
{
    if (!Ps2UserMusic::active())
        return;
    if (Ps2UserMusic::finished())
        handleTrackFinished();
}

void refreshLibrary()
{
    configLoad();
    char keepFile[96];
    std::snprintf(keepFile, sizeof(keepFile), "%s", s_currentFile);
    const int oldSelected = s_selected;
    char oldSelectedFile[96] = "";
    if (oldSelected >= 0 && oldSelected < static_cast<int>(s_tracks.size()))
        std::snprintf(oldSelectedFile, sizeof(oldSelectedFile), "%s", s_tracks[oldSelected].file);

    s_tracks.clear();
    const std::string dir = musicDirectory();
    std::vector<std::string> names;
    if (!PlatformStorage::listPathEntries(dir, names))
    {
        PlatformStorage::mkdirs(dir);
        names.clear();
        PlatformStorage::listPathEntries(dir, names);
    }
    for (const std::string &name : names)
    {
        if (s_tracks.size() >= 256)
            break;
        if (!fileSafeForConfig(name.c_str()))
            continue;
        if (!hasSuffix(name.c_str(), ".mp3") && !hasSuffix(name.c_str(), ".wav"))
            continue;
        const std::string full = PlatformStorage::join(dir, name);
        if (PlatformStorage::pathIsDirectory(full))
            continue;
        const long long size = static_cast<long long>(PlatformStorage::getFileSize(full));
        if (size <= 0)
            continue;
        if (!audioLooksSupported(full, static_cast<long>(size)))
            continue;
        Track t;
        std::snprintf(t.file, sizeof(t.file), "%s", name.c_str());
        trackLabelFromFile(name.c_str(), t.label, static_cast<int>(sizeof(t.label)));
        s_tracks.push_back(t);
    }

    std::sort(s_tracks.begin(), s_tracks.end(), [](const Track &a, const Track &b)
    {
        const int c = strcasecmp(a.label, b.label);
        if (c != 0)
            return c < 0;
        return strcasecmp(a.file, b.file) < 0;
    });

    s_selected = 0;
    if (s_tracks.empty())
    {
        s_current = -1;
        s_played.clear();
        return;
    }
    const char *wantSel = oldSelectedFile[0] ? oldSelectedFile : s_savedTrack;
    for (int i = 0; i < static_cast<int>(s_tracks.size()); ++i)
    {
        if (wantSel[0] && strcasecmp(s_tracks[i].file, wantSel) == 0)
        {
            s_selected = i;
            break;
        }
    }
    if (!s_currentFile[0] && s_savedTrack[0])
        std::snprintf(s_currentFile, sizeof(s_currentFile), "%.95s", keepFile);
    findCurrentIndex();
    s_played.assign(s_tracks.size(), 0);
    if (s_current >= 0)
        s_played[static_cast<std::size_t>(s_current)] = 1;
}

int trackCount() { return static_cast<int>(s_tracks.size()); }

const char *trackLabel(int i)
{
    return (i >= 0 && i < static_cast<int>(s_tracks.size())) ? s_tracks[static_cast<std::size_t>(i)].label : "";
}

const char *trackFile(int i)
{
    return (i >= 0 && i < static_cast<int>(s_tracks.size())) ? s_tracks[static_cast<std::size_t>(i)].file : "";
}

int selectedIndex() { return s_selected; }

void setSelectedIndex(int i)
{
    if (s_tracks.empty())
    {
        s_selected = 0;
        return;
    }
    const int n = static_cast<int>(s_tracks.size());
    i %= n;
    if (i < 0)
        i += n;
    s_selected = i;
}

int currentIndex()
{
    findCurrentIndex();
    return s_current;
}

bool active() { return Ps2UserMusic::active(); }
bool playing() { return Ps2UserMusic::playing(); }
bool paused() { return Ps2UserMusic::paused(); }
bool finished() { return Ps2UserMusic::finished(); }
unsigned int positionMs() { return Ps2UserMusic::positionMs(); }
unsigned int durationMs() { return Ps2UserMusic::durationMs(); }

int loopMode() { return s_loopMode; }

const char *loopName()
{
    return s_loopMode == LOOP_SONG ? "Song" : s_loopMode == LOOP_PLAYLIST ? "Playlist" : "Off";
}

void cycleLoop()
{
    s_loopMode = (s_loopMode + 1) % 3;
    configSave();
    char msg[64];
    std::snprintf(msg, sizeof(msg), "Loop: %s", loopName());
    setNotice(msg);
}

bool shuffle() { return s_shuffle; }

void toggleShuffle()
{
    s_shuffle = !s_shuffle;
    configSave();
    setNotice(s_shuffle ? "Shuffle: On" : "Shuffle: Off");
}

int volume() { return s_volume; }

void changeVolume(int delta)
{
    int v = s_volume + delta;
    if (v < 0)
        v = 0;
    if (v > 10)
        v = 10;
    if (v == s_volume)
        return;
    s_volume = v;
    Ps2UserMusic::setVolume(static_cast<float>(s_volume) / 10.0f);
    configSave();
    char msg[64];
    std::snprintf(msg, sizeof(msg), "Volume: %d/10", s_volume);
    setNotice(msg);
}

void playSelected()
{
    if (s_tracks.empty())
    {
        setNotice("No tracks in music/");
        return;
    }
    playTrackInternal(s_selected, true);
}

void togglePlayPause()
{
    if (s_tracks.empty())
    {
        setNotice("No tracks in music/");
        return;
    }
    if (!Ps2UserMusic::active() || s_selected != s_current)
    {
        playTrackInternal(s_selected, true);
        return;
    }
    if (Ps2UserMusic::paused())
    {
        Ps2UserMusic::pause(false);
        s_endHandled = false;
        setNotice("Playing");
    }
    else if (Ps2UserMusic::finished())
    {
        playTrackInternal(s_current, true);
    }
    else
    {
        Ps2UserMusic::pause(true);
        setNotice("Paused");
    }
}

void stopPlayback()
{
    Ps2UserMusic::stop();
    s_current = -1;
    s_currentFile[0] = 0;
    std::fill(s_played.begin(), s_played.end(), 0);
    s_endHandled = false;
    setNotice("Stopped");
}

void nextTrack()
{
    if (s_tracks.empty())
    {
        setNotice("No tracks in music/");
        return;
    }
    int next;
    if (s_shuffle)
    {
        next = randomOtherTrack(false);
        if (next < 0)
            next = 0;
    }
    else
    {
        next = nextSequential(s_current >= 0 ? s_current : s_selected);
    }
    playTrackInternal(next, true);
}

void prevTrack()
{
    if (s_tracks.empty())
    {
        setNotice("No tracks in music/");
        return;
    }
    const int n = static_cast<int>(s_tracks.size());
    const int cur = s_current >= 0 ? s_current : s_selected;
    const int prev = (cur - 1 + n) % n;
    playTrackInternal(prev, true);
}

void seekByMs(int deltaMs)
{
    if (!Ps2UserMusic::active())
    {
        setNotice("Nothing is playing");
        return;
    }
    long target = static_cast<long>(Ps2UserMusic::positionMs()) + static_cast<long>(deltaMs);
    if (target < 0)
        target = 0;
    const unsigned int dur = Ps2UserMusic::durationMs();
    if (dur && target > static_cast<long>(dur))
        target = static_cast<long>(dur);
    Ps2UserMusic::seekMs(static_cast<unsigned int>(target));
    s_endHandled = false;
    char msg[64];
    const unsigned int ms = Ps2UserMusic::positionMs();
    std::snprintf(msg, sizeof(msg), "%s %u:%02u", deltaMs < 0 ? "Seek -" : "Seek +",
                  ms / 60000u, (ms / 1000u) % 60u);
    setNotice(msg);
}

const char *statusText()
{
    if (s_notice[0] && nowMs() - s_noticeAt < 3500ull)
        return s_notice;
    if (s_tracks.empty())
        return "No tracks in music/";
    if (!Ps2UserMusic::active())
        return "Stopped";
    if (Ps2UserMusic::paused())
        return "Paused";
    if (Ps2UserMusic::finished())
        return "Finished";
    return "Playing";
}

bool openedDirect() { return s_openedDirect; }
void setOpenedDirect(bool v) { s_openedDirect = v; }
} // namespace MusicPlayer

#endif // PS2_PLATFORM
