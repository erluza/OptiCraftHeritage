#include "mods/tourmalinesmp/SkinRestorer.h"

#include "mods/ModManager.h"

#include "client/Minecraft.h"
#include "net/minecraft/src/AuthJson.h"
#include "net/minecraft/src/EntityPlayer.h"
#include "net/minecraft/src/EntityPlayerSP.h"
#include "net/minecraft/src/World.h"
#include "net/minecraft/src/skin/SkinManager.h"
#if PLATFORM_PS2
#include "net/minecraft/src/skin/SkinDownloader.h"
#endif
#include "platform/Log.h"
#include "platform/PlatformAuth.h"
#include "platform/PlatformConfig.h"
#include "platform/Storage.h"
#include "platform/Thread.h"
#include "platform/tuning/PlatformClientTuning.h"
#include "java/System.h"

#ifdef PS2_PLATFORM
#include "ps2/system/Ps2ThreadPriority.h"
#endif

#include "stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace
{
constexpr long long kSuccessTtlMs = 24LL * 60LL * 60LL * 1000LL;
constexpr long long kNotFoundRetryMs = 60LL * 60LL * 1000LL;
constexpr long long kErrorRetryMs = 5LL * 60LL * 1000LL;
constexpr std::size_t kMaxPngBytes = 512u * 1024u;

std::string toLower(const std::string &text)
{
    std::string out = text;
    for (char &c : out)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool decodeBase64(const std::string &in, std::string &out)
{
    static const signed char table[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-2,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };
    out.clear();
    out.reserve((in.size() * 3) / 4);
    int val = 0;
    int bits = -8;
    for (unsigned char c : in)
    {
        if (c == '=' || c < 32)
            continue;
        const int decoded = table[c];
        if (decoded < 0)
            return false;
        val = (val << 6) + decoded;
        bits += 6;
        if (bits >= 0)
        {
            out.push_back(static_cast<char>((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return true;
}

bool readPngDimensions(const std::vector<unsigned char> &png, int &width, int &height)
{
    static const unsigned char magic[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (png.size() < 33 || std::memcmp(png.data(), magic, 8) != 0)
        return false;
    width = (static_cast<int>(png[16]) << 24) | (static_cast<int>(png[17]) << 16) |
            (static_cast<int>(png[18]) << 8) | static_cast<int>(png[19]);
    height = (static_cast<int>(png[20]) << 24) | (static_cast<int>(png[21]) << 16) |
             (static_cast<int>(png[22]) << 8) | static_cast<int>(png[23]);
    return width > 0 && height > 0;
}

bool detectSlimHeuristic(const unsigned char *rgba, int width, int height)
{
    if (rgba == nullptr || width != 64 || height != 64)
        return false;
    const auto alphaAt = [&](int x, int y) -> unsigned char
    {
        return rgba[(static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u + 3u];
    };
    bool rightOuter = alphaAt(50, 16) < 128 && alphaAt(54, 20) < 128;
    bool leftOuter = alphaAt(42, 48) < 128 && alphaAt(46, 52) < 128;
    // Slim skins leave the classic 4px arm strip unused/transparent. Checking
    // either arm handles skins that only painted one side's base.
    if (rightOuter || leftOuter)
        return true;
    return false;
}

bool processPngBytes(const std::vector<unsigned char> &input, bool hasModelHint, bool modelSlim,
                     bool &outSlim, int &outWidth, int &outHeight, std::vector<unsigned char> &outPng)
{
    if (input.empty() || input.size() > kMaxPngBytes)
        return false;
    int width = 0, height = 0;
    if (!readPngDimensions(input, width, height))
        return false;
    if (width != 64 || (height != 32 && height != 64))
        return false;

    int decodedW = 0, decodedH = 0, comp = 0;
    unsigned char *rgba = stbi_load_from_memory(input.data(), static_cast<int>(input.size()),
        &decodedW, &decodedH, &comp, 4);
    if (rgba == nullptr)
        return false;
    if (decodedW != 64 || (decodedH != 32 && decodedH != 64))
    {
        stbi_image_free(rgba);
        return false;
    }
    width = decodedW;
    height = decodedH;

    bool slim = false;
    if (height == 64)
        slim = hasModelHint ? modelSlim : detectSlimHeuristic(rgba, width, height);

    // Legacy ImageBufferDownload parity: wipe a fully opaque head overlay
    // (that's the old "Notch black helmet" skin format) to transparent.
    bool hatTransparent = false;
    for (int y = 0; y < 16 && !hatTransparent; ++y)
    {
        for (int x = 32; x < 64; ++x)
        {
            if (rgba[(static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u + 3u] < 128)
            {
                hatTransparent = true;
                break;
            }
        }
    }
    if (!hatTransparent)
    {
        for (int y = 0; y < 16; ++y)
            for (int x = 32; x < 64; ++x)
                rgba[(static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u + 3u] = 0;
    }

    if (height == 32)
    {
        // 1.2.5 player textures require base layers opaque; overlays live in
        // the hat area we just sanitized.
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 32; ++x)
                rgba[(static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u + 3u] = 255;
        for (int y = 16; y < 32; ++y)
            for (int x = 0; x < 64; ++x)
                rgba[(static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u + 3u] = 255;
    }

    int encodedLen = 0;
    unsigned char *encoded = stbi_write_png_to_mem(rgba, width * 4, width, height, 4, &encodedLen);
    stbi_image_free(rgba);
    if (encoded == nullptr || encodedLen <= 0)
    {
        if (encoded != nullptr)
            STBIW_FREE(encoded);
        return false;
    }
    outPng.assign(encoded, encoded + encodedLen);
    STBIW_FREE(encoded);
    outSlim = slim;
    outWidth = width;
    outHeight = height;
    return true;
}

bool httpsGet(const std::string &url, std::string &body, int &status, std::string &error)
{
    PlatformAuth::HttpRequest request;
    request.url = url;
    request.method = "GET";
    request.headers.emplace_back("Accept", "application/json, image/png, */*");
    // Skin/profile lookups are public, read-only requests. On PS2 the console
    // has no reliable clock/trust-store path for public TLS, so skip
    // certificate validation for these calls only; Microsoft login keeps full
    // verification through the default verifyCertificate=true path.
#if PLATFORM_PS2
    request.verifyCertificate = false;
#endif
    PlatformAuth::HttpResponse response;
    if (!PlatformAuth::httpsRequest(request, response))
    {
        error = "network unavailable";
        if (!response.transportDetail.empty())
        {
            error = response.transportDetail;
            MC_LOG_WARN("skins", "[Tourmaline] HTTPS failed for %s: %s\n", url.c_str(), response.transportDetail.c_str());
        }
        return false;
    }
    status = response.status;
    body = std::move(response.body);
    return true;
}

bool parseProfileSkin(const std::string &body, std::string &outUuid, std::string &outName,
                      std::string &outSkinUrl, bool &outModelSlim)
{
    AuthJson::Value root;
    if (!AuthJson::parse(body, root))
        return false;
    const AuthJson::Value *id = root.member("id");
    if (id == nullptr || !id->isString() || id->text.empty())
        return false;
    outUuid = id->text;
    if (const AuthJson::Value *name = root.member("name"))
        outName = name->textOr("");
    const AuthJson::Value *props = root.member("properties");
    if (props == nullptr || props->type != AuthJson::Value::Type::Array)
        return false;
    for (const AuthJson::Value &prop : props->array)
    {
        if (prop.type != AuthJson::Value::Type::Object)
            continue;
        const AuthJson::Value *pname = prop.member("name");
        if (pname == nullptr || pname->textOr("") != "textures")
            continue;
        const AuthJson::Value *value = prop.member("value");
        if (value == nullptr || !value->isString())
            continue;
        std::string decoded;
        if (!decodeBase64(value->text, decoded))
            continue;
        AuthJson::Value texturesDoc;
        if (!AuthJson::parse(decoded, texturesDoc))
            continue;
        const AuthJson::Value *textures = texturesDoc.member("textures");
        const AuthJson::Value *skin = textures != nullptr ? textures->member("SKIN") : nullptr;
        if (skin == nullptr)
            continue;
        const AuthJson::Value *url = skin->member("url");
        if (url != nullptr)
            outSkinUrl = url->textOr("");
        const AuthJson::Value *metadata = skin->member("metadata");
        const AuthJson::Value *model = metadata != nullptr ? metadata->member("model") : nullptr;
        outModelSlim = model != nullptr && model->textOr("") == "slim";
        return !outSkinUrl.empty();
    }
    return false;
}

std::string httpsSkinUrl(std::string url)
{
    if (url.rfind("http://", 0) == 0)
        url = "https://" + url.substr(7);
    return url;
}
} // namespace

SkinRestorer &SkinRestorer::instance()
{
    static SkinRestorer instance;
    return instance;
}

SkinRestorer::SkinRestorer()
{
}

SkinRestorer::~SkinRestorer()
{
    shutdown();
}

std::string SkinRestorer::lowerAscii(const std::string &text)
{
    return toLower(text);
}

bool SkinRestorer::validUsername(const std::string &text)
{
    if (text.empty() || text.size() > 16)
        return false;
    for (unsigned char c : text)
    {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_'))
            return false;
    }
    return true;
}

bool SkinRestorer::platformSupported() const
{
#if PLATFORM_HAS_ONLINE_SKIN_DOWNLOAD
    return PlatformAuth::microsoftLoginSupported();
#else
    return false;
#endif
}

void SkinRestorer::ensureInit()
{
    if (m_initialized)
        return;
    m_initialized = true;
    m_cacheDir = PlatformStorage::join(ModManager::getInstance().getGameModsDir(), "tourmalinesmp");
    m_cacheDir = PlatformStorage::join(m_cacheDir, "skin_cache");
#if PLATFORM_PS2
    // PS2 memory cards flatten subdirectories and cap each file name at 32
    // characters. The long mods/tourmalinesmp/skin_cache/<name>.png path
    // truncated both the .png and .meta to the same 32-char name, so the
    // metadata overwrote the texture and loading fell back to the missing
    // texture checkerboard. Keep the memory-card cache in one short top-level
    // directory with short file names instead; USB/other platforms keep the
    // regular path.
    const bool memoryCard = m_cacheDir.rfind("mc0:", 0) == 0 || m_cacheDir.rfind("mc1:", 0) == 0;
    if (memoryCard)
        m_cacheDir = PlatformStorage::join(m_cacheDir.substr(0, 4), "tourmalinesmp_skins");
#endif
    m_rawPrefix = "%raw%" + m_cacheDir;
    PlatformStorage::mkdirs(m_cacheDir);
}

std::string SkinRestorer::metaPathFor(const std::string &key) const
{
    return PlatformStorage::join(m_cacheDir, key + ".meta");
}

std::string SkinRestorer::pngPathFor(const std::string &key) const
{
    return PlatformStorage::join(m_cacheDir, key + ".png");
}

SkinRestorer::Entry &SkinRestorer::entryFor(const std::string &username)
{
    const std::string key = lowerAscii(username);
    auto it = m_entries.find(key);
    if (it != m_entries.end())
    {
        if (it->second.lookupName.empty())
            it->second.lookupName = username;
        return it->second;
    }
    Entry entry;
    entry.key = key;
    entry.lookupName = username;
    entry.displayName = username;
    auto inserted = m_entries.emplace(key, std::move(entry));
    return inserted.first->second;
}

void SkinRestorer::loadEntryFromDisk(Entry &entry)
{
    entry.loaded = true;
    std::vector<unsigned char> metaBytes;
    if (!PlatformStorage::readFile(metaPathFor(entry.key), metaBytes) || metaBytes.empty())
        return;
    std::string meta(metaBytes.begin(), metaBytes.end());
    bool foundFlag = false;
    long long fetched = 0;
    std::string name;
    std::string model;
    int width = 0, height = 0;
    std::size_t start = 0;
    while (start < meta.size())
    {
        std::size_t end = meta.find('\n', start);
        std::string line;
        if (end == std::string::npos)
        {
            line = meta.substr(start);
            start = meta.size();
        }
        else
        {
            line = meta.substr(start, end - start);
            start = end + 1;
        }
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string k = line.substr(0, eq);
        const std::string v = line.substr(eq + 1);
        if (k == "found") foundFlag = (v == "1" || v == "true");
        else if (k == "name") name = v;
        else if (k == "model") model = v;
        else if (k == "width") width = std::atoi(v.c_str());
        else if (k == "height") height = std::atoi(v.c_str());
        else if (k == "fetched") fetched = std::atoll(v.c_str());
    }
    if (fetched > 0 && fetched < 1000000000000LL)
        fetched *= 1000LL;
    entry.fetchedAtMs = fetched > 0 ? fetched : 0;
    if (!foundFlag)
    {
        entry.found = false;
        entry.attempted = true;
        entry.error = "not premium";
        entry.nextAttemptMs = entry.fetchedAtMs > 0 ? entry.fetchedAtMs + kNotFoundRetryMs : 0;
        return;
    }
    entry.attempted = true;
    const std::string pngPath = pngPathFor(entry.key);
    const std::int64_t fileSize = PlatformStorage::getFileSize(pngPath);
    if (fileSize <= 8 || fileSize > static_cast<std::int64_t>(kMaxPngBytes))
        return;
    unsigned char sig[8] = {};
    if (!PlatformStorage::readFileRange(pngPath, 0, sig, sizeof(sig)))
        return;
    static const unsigned char magic[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (std::memcmp(sig, magic, 8) != 0)
        return;
    if (!name.empty())
        entry.displayName = name;
    entry.found = true;
    entry.modern = (model == "slim" ? true : (height == 64));
    entry.slim = (height == 64 && model == "slim");
    entry.width = width > 0 ? width : 64;
    entry.height = height > 0 ? height : 64;
    entry.rawPath = "%raw%" + pngPath;
}

bool SkinRestorer::isRestoredPath(const std::string &texturePath) const
{
    return !m_rawPrefix.empty() && texturePath.size() >= m_rawPrefix.size() &&
        texturePath.compare(0, m_rawPrefix.size(), m_rawPrefix) == 0;
}

void SkinRestorer::storeResult(const FetchResult &result)
{
    Entry &entry = entryFor(result.username);
    entry.key = result.key;
    entry.attempted = true;
    const long long now = System::currentTimeMillis();
    entry.inFlight = false;
    entry.queued = false;
    if (result.success && !result.png.empty())
    {
        PlatformStorage::mkdirs(m_cacheDir);
        const std::string pngPath = pngPathFor(entry.key);
        bool written = PlatformStorage::writeFile(pngPath, result.png.data(), result.png.size());
        char meta[256];
        std::snprintf(meta, sizeof(meta),
            "found=1\nname=%s\nmodel=%s\nwidth=%d\nheight=%d\nfetched=%lld\n",
            result.username.c_str(),
            (result.height == 64 && result.slim) ? "slim" : "classic",
            result.width, result.height, now);
        const bool metaWritten = PlatformStorage::writeFile(metaPathFor(entry.key), meta, std::strlen(meta));
        if (written && metaWritten)
        {
            entry.loaded = true;
            entry.found = true;
            entry.modern = (result.height == 64);
            entry.slim = (result.height == 64 && result.slim);
            entry.width = result.width;
            entry.height = result.height;
            entry.rawPath = "%raw%" + pngPath;
            entry.fetchedAtMs = now;
            entry.nextAttemptMs = now + kSuccessTtlMs;
            entry.error.clear();
            if (!result.username.empty())
                entry.displayName = result.username;
            return;
        }
        entry.error = "could not save skin";
        entry.nextAttemptMs = now + kErrorRetryMs;
        return;
    }

    entry.error = result.error.empty() ? (result.notFound ? "not premium" : "download failed") : result.error;
    if (entry.found && !entry.rawPath.empty())
    {
        // A failed refresh must not remove a working cached skin.
        entry.nextAttemptMs = now + (result.notFound ? kNotFoundRetryMs : kErrorRetryMs);
        return;
    }
    entry.loaded = true;
    entry.found = false;
    entry.nextAttemptMs = now + (result.notFound ? kNotFoundRetryMs : kErrorRetryMs);
    if (result.notFound)
    {
        PlatformStorage::mkdirs(m_cacheDir);
        char meta[160];
        std::snprintf(meta, sizeof(meta), "found=0\nname=%s\nfetched=%lld\n",
            result.username.c_str(), now);
        PlatformStorage::writeFile(metaPathFor(entry.key), meta, std::strlen(meta));
    }
}

void SkinRestorer::drainResults()
{
    std::vector<FetchResult> local;
    {
        std::lock_guard<PlatformMutex> guard(m_resultMutex);
        local.swap(m_results);
    }
    for (const FetchResult &result : local)
        storeResult(result);
}

void SkinRestorer::processWorker()
{
    if (m_worker != nullptr && !m_working.load())
    {
        m_worker->join();
        delete m_worker;
        m_worker = nullptr;
        for (const std::string &key : m_workerBatch)
        {
            auto it = m_entries.find(key);
            if (it != m_entries.end())
                it->second.inFlight = false;
        }
        m_workerBatch.clear();
        m_workerNames.clear();
    }
    drainResults();
}

void SkinRestorer::startWorkerIfNeeded()
{
    if (!platformSupported() || m_worker != nullptr || m_waiting.empty())
        return;
    m_workerBatch.swap(m_waiting);
    m_workerNames.clear();
    m_workerNames.reserve(m_workerBatch.size());
    for (const std::string &key : m_workerBatch)
    {
        auto it = m_entries.find(key);
        if (it != m_entries.end())
        {
            it->second.queued = false;
            it->second.inFlight = true;
            m_workerNames.push_back(it->second.lookupName.empty()
                ? it->second.key : it->second.lookupName);
        }
        else
        {
            m_workerNames.push_back(key);
        }
    }
    m_cancel.store(false);
    m_working.store(true);
    m_worker = new PlatformThread();
#ifdef PS2_PLATFORM
    const int priority = Ps2ThreadPriority::kNetwork;
#else
    const int priority = 64;
#endif
    if (!m_worker->start(&SkinRestorer::workerEntry, this, 128 * 1024, priority))
    {
        delete m_worker;
        m_worker = nullptr;
        m_working.store(false);
        for (const std::string &key : m_workerBatch)
        {
            auto it = m_entries.find(key);
            if (it != m_entries.end())
            {
                it->second.inFlight = false;
                it->second.error = "worker unavailable";
                it->second.nextAttemptMs = System::currentTimeMillis() + kErrorRetryMs;
            }
        }
        m_workerBatch.clear();
        m_workerNames.clear();
    }
}

void *SkinRestorer::workerEntry(void *argument)
{
    static_cast<SkinRestorer *>(argument)->runWorker();
    return nullptr;
}

void SkinRestorer::runWorker()
{
    const std::vector<std::string> batch = m_workerBatch;
    const std::vector<std::string> names = m_workerNames;
    for (std::size_t batchIndex = 0; batchIndex < batch.size(); ++batchIndex)
    {
        if (m_cancel.load())
            break;
        const std::string &key = batch[batchIndex];
        std::string username = batchIndex < names.size() ? names[batchIndex] : key;
        if (username.empty())
            username = key;

        FetchResult result;
        result.key = key;
        result.username = username;

        if (!validUsername(username))
        {
            result.notFound = true;
            result.error = "invalid username";
        }
        else
        {
            std::string body;
            std::string error;
            int status = 0;
            std::string profileUuid;
            std::string profileName;
            std::string skinUrl;
            bool metadataSlim = false;
            bool haveMetadata = false;
            bool done = false;

            if (httpsGet("https://api.mojang.com/users/profiles/minecraft/" + username, body, status, error))
            {
                if (status == 200)
                {
                    AuthJson::Value userDoc;
                    if (AuthJson::parse(body, userDoc))
                    {
                        const AuthJson::Value *id = userDoc.member("id");
                        if (id != nullptr && id->isString())
                            profileUuid = id->text;
                        if (const AuthJson::Value *nm = userDoc.member("name"))
                            profileName = nm->textOr("");
                    }
                }
                else if (status == 204 || status == 404)
                {
                    result.notFound = true;
                    result.error = "not premium";
                    done = true;
                }
            }

            if (!done && !profileUuid.empty())
            {
                if (httpsGet("https://sessionserver.mojang.com/session/minecraft/profile/" + profileUuid,
                        body, status, error) && status == 200)
                {
                    std::string parsedUuid;
                    if (parseProfileSkin(body, parsedUuid, profileName, skinUrl, metadataSlim))
                        haveMetadata = true;
                }
            }

            if (!done && !skinUrl.empty())
            {
                std::vector<unsigned char> pngBytes;
                std::string pngBody;
                if (httpsGet(httpsSkinUrl(skinUrl), pngBody, status, error) && status == 200)
                {
                    pngBytes.assign(pngBody.begin(), pngBody.end());
                    bool slim = false;
                    int w = 0, h = 0;
                    std::vector<unsigned char> cleaned;
                    if (processPngBytes(pngBytes, haveMetadata, metadataSlim, slim, w, h, cleaned))
                    {
                        result.success = true;
                        result.slim = slim;
                        result.width = w;
                        result.height = h;
                        result.png = std::move(cleaned);
                        if (!profileName.empty())
                            result.username = profileName;
                        done = true;
                    }
                }
            }

            if (!done)
            {
                // Direct minotar fallback for builds/endpoints where the
                // Mojang profile chain is unavailable or rate-limited.
                std::string minotarBody;
                std::string minotarError;
                int minotarStatus = 0;
                if (httpsGet("https://minotar.net/skin/" + username, minotarBody, minotarStatus, minotarError))
                {
                    if (minotarStatus == 200)
                    {
                        std::vector<unsigned char> pngBytes(minotarBody.begin(), minotarBody.end());
                        bool slim = false;
                        int w = 0, h = 0;
                        std::vector<unsigned char> cleaned;
                        if (processPngBytes(pngBytes, haveMetadata, metadataSlim, slim, w, h, cleaned))
                        {
                            result.success = true;
                            result.slim = slim;
                            result.width = w;
                            result.height = h;
                            result.png = std::move(cleaned);
                            if (!profileName.empty())
                                result.username = profileName;
                        }
                        else if (result.error.empty())
                            result.error = "invalid skin image";
                    }
                    else if (minotarStatus == 204 || minotarStatus == 404)
                    {
                        result.notFound = true;
                        result.error = "not premium";
                    }
                    else if (result.error.empty())
                    {
                        result.error = "skin service error";
                    }
                }
                else if (result.error.empty())
                {
                    result.error = minotarError.empty() ? "network unavailable" : minotarError;
                }
            }

#if PLATFORM_PS2
            if (!done && !result.success && !result.notFound)
            {
                // The PS2 has an older, smaller TLS stack than desktop; if every
                // HTTPS endpoint failed (TLS, heap, DNS or firewall), reuse the
                // existing raw-HTTP skin downloader which has fixed-IP fallbacks
                // for crafthead.net/minotar.net. The slim heuristic still applies.
                SkinDownloadResult fallback = SkinDownloader::downloadSkin(username, nullptr);
                if (fallback.success && !fallback.pngData.empty())
                {
                    bool slim = false;
                    int w = 0, h = 0;
                    std::vector<unsigned char> cleaned;
                    if (processPngBytes(fallback.pngData, false, false, slim, w, h, cleaned))
                    {
                        result.success = true;
                        result.notFound = false;
                        result.slim = slim;
                        result.width = w;
                        result.height = h;
                        result.png = std::move(cleaned);
                        result.error.clear();
                        if (!profileName.empty())
                            result.username = profileName;
                    }
                    else if (result.error.empty())
                    {
                        result.error = "invalid skin image";
                    }
                }
                else if (result.error.empty() && !fallback.errorMessage.empty())
                {
                    result.error = fallback.errorMessage;
                }
            }
#endif
        }

        {
            std::lock_guard<PlatformMutex> guard(m_resultMutex);
            m_results.push_back(std::move(result));
        }
    }
    m_working.store(false);
}

void SkinRestorer::tick(Minecraft *mc, bool inMultiplayerSession, bool masterEnabled, bool preferPremium)
{
    ensureInit();
    m_masterEnabled = masterEnabled;
    m_preferPremium = preferPremium;
    const bool supported = platformSupported();
    const bool active = inMultiplayerSession && masterEnabled && supported;
    m_active = active;

    processWorker();

    if (!active)
    {
        if (m_working.load() && m_worker != nullptr)
            m_cancel.store(true);
        for (std::string &key : m_waiting)
        {
            auto it = m_entries.find(key);
            if (it != m_entries.end())
                it->second.queued = false;
        }
        m_waiting.clear();
        applyToPlayers(mc); // reverts any previously restored textures
        return;
    }

    if (mc == nullptr || mc->theWorld == nullptr)
        return;

    if (m_refreshRequested)
    {
        m_refreshRequested = false;
        if (m_working.load() && m_worker != nullptr)
            m_cancel.store(true);
        for (auto &pair : m_entries)
        {
            Entry &entry = pair.second;
            entry.fetchedAtMs = 0;
            entry.nextAttemptMs = 0;
        }
    }

    // Collect active usernames: local player (needed for the premium option
    // and status preview) plus every other tracked player.
    std::unordered_set<std::string> seen;
    auto consider = [&](const std::string &name)
    {
        if (!validUsername(name))
            return;
        const std::string key = lowerAscii(name);
        if (!seen.insert(key).second)
            return;
        Entry &entry = entryFor(name);
        if (!entry.loaded)
            loadEntryFromDisk(entry);
        if (entry.displayName.empty())
            entry.displayName = name;
    };

    if (mc->thePlayer != nullptr)
        consider(std::string(mc->thePlayer->username));
    if (mc->thePlayerOne != nullptr)
        consider(std::string(mc->thePlayerOne->username));
    for (EntityPlayer *player : mc->theWorld->playerEntities)
    {
        if (player != nullptr)
            consider(std::string(player->username));
    }

    const long long now = System::currentTimeMillis();
    for (const std::string &key : seen)
    {
        auto it = m_entries.find(key);
        if (it == m_entries.end())
            continue;
        Entry &entry = it->second;
        if (entry.queued || entry.inFlight)
            continue;
        bool need = false;
        if (!entry.found)
            need = true;
        else if (entry.fetchedAtMs <= 0 || now - entry.fetchedAtMs >= kSuccessTtlMs)
            need = true;
        if (!need || now < entry.nextAttemptMs)
            continue;
        entry.queued = true;
        m_waiting.push_back(key);
    }

    startWorkerIfNeeded();
    applyToPlayers(mc);
}

void SkinRestorer::applyToPlayers(Minecraft *mc)
{
    if (mc == nullptr || mc->theWorld == nullptr || m_rawPrefix.empty())
    {
        m_restoredPlayers = 0;
        m_selfApplied = false;
        return;
    }

    int restored = 0;
    bool selfApplied = false;
    std::unordered_set<EntityPlayer *> visited;

    const auto processPlayer = [&](EntityPlayer *player)
    {
        if (player == nullptr || !visited.insert(player).second)
            return;
        const bool isLocal = (player == mc->thePlayer || player == mc->thePlayerOne ||
                              player == mc->thePlayer2);
        const std::string username = player->username;
        if (username.empty())
            return;
        const std::string key = lowerAscii(username);
        auto it = m_entries.find(key);
        const bool hasPremium = it != m_entries.end() && it->second.found && !it->second.rawPath.empty();
        const bool wantPremium = m_active && hasPremium && (!isLocal || m_preferPremium);
        if (wantPremium)
        {
            const Entry &entry = it->second;
            const std::string &tex = entry.rawPath;
            const bool modern = entry.modern;
            const bool slim = entry.slim;
            if (player->getEntityTexture() != tex || player->skinModern != modern ||
                player->skinSlim != slim)
            {
                player->setEntityTexture(tex);
                player->skinModern = modern;
                player->skinSlim = slim;
            }
            ++restored;
            if (isLocal)
                selfApplied = true;
        }
        else if (isRestoredPath(player->getEntityTexture()))
        {
            if (isLocal)
            {
                const bool playerTwo = (player == mc->thePlayer2 && mc->isSplitScreenActive());
                const std::string heritage = playerTwo
                    ? SkinManager::getPlayer2SkinTexture()
                    : SkinManager::getActiveSkinTexture();
                player->setEntityTexture(heritage);
            }
            else
            {
                player->setEntityTexture("/mob/char.png");
            }
            player->skinModern = false;
            player->skinSlim = false;
        }
    };

    processPlayer(mc->thePlayer);
    processPlayer(mc->thePlayerOne);
    processPlayer(mc->thePlayer2);
    for (EntityPlayer *player : mc->theWorld->playerEntities)
        processPlayer(player);
    m_restoredPlayers = restored;
    m_selfApplied = selfApplied;
}

void SkinRestorer::requestImmediate()
{
}

void SkinRestorer::requestRefresh()
{
    m_refreshRequested = true;
}

void SkinRestorer::revertAll(Minecraft *mc)
{
    if (mc != nullptr && mc->theWorld != nullptr && !m_rawPrefix.empty())
    {
        for (EntityPlayer *player : mc->theWorld->playerEntities)
        {
            if (player == nullptr)
                continue;
            if (!isRestoredPath(player->getEntityTexture()))
                continue;
            const bool isLocal = (player == mc->thePlayer || player == mc->thePlayerOne ||
                                  player == mc->thePlayer2);
            if (isLocal)
            {
                const bool playerTwo = (player == mc->thePlayer2 && mc->isSplitScreenActive());
                player->setEntityTexture(playerTwo ? SkinManager::getPlayer2SkinTexture()
                                                   : SkinManager::getActiveSkinTexture());
            }
            else
            {
                player->setEntityTexture("/mob/char.png");
            }
            player->skinModern = false;
            player->skinSlim = false;
        }
    }
    m_restoredPlayers = 0;
    m_selfApplied = false;
}

void SkinRestorer::shutdown()
{
    m_cancel.store(true);
    if (m_worker != nullptr)
    {
        if (m_worker->joinable() && !m_worker->isCurrent())
            m_worker->join();
        delete m_worker;
        m_worker = nullptr;
    }
    m_working.store(false);
    m_workerBatch.clear();
    m_waiting.clear();
    m_results.clear();
}

SkinRestorer::Status SkinRestorer::status(const std::string &selfUsername) const
{
    Status s;
    s.supported = platformSupported();
    s.masterEnabled = m_masterEnabled;
    s.preferPremium = m_preferPremium;
    s.restoredPlayers = m_restoredPlayers;
    s.selfApplied = m_selfApplied;

    if (!selfUsername.empty())
    {
        const std::string key = lowerAscii(selfUsername);
        auto it = m_entries.find(key);
        if (it != m_entries.end())
        {
            const Entry &e = it->second;
            s.selfResolved = e.found;
            s.selfPending = e.queued || e.inFlight;
            s.selfNegative = e.attempted && !e.found && !s.selfPending;
            s.selfModern = e.modern;
            s.selfSlim = e.slim;
            s.selfWidth = e.width;
            s.selfHeight = e.height;
            s.selfError = e.error;
        }
    }
    for (const auto &pair : m_entries)
    {
        const Entry &e = pair.second;
        if (e.found)
            ++s.cacheCount;
        if (e.queued || e.inFlight)
            ++s.pendingCount;
    }
    return s;
}
