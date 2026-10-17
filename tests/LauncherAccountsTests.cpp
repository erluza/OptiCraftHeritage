// LauncherAccountsTests -- unit checks for the PrismLauncher/MultiMC
// accounts.json reader behind the offline Microsoft account import.
// Build: ctest -R LauncherAccountsTests (or, standalone, g++ over this
// file plus src/net/minecraft/src/{LauncherAccounts,AuthJson}.cpp; the
// file supplies the PlatformStorage stubs its link needs).

#include <cstdio>
#include <string>
#include <vector>

#include "net/minecraft/src/LauncherAccounts.h"
#include "platform/Storage.h"

namespace
{
int failures = 0;

void check(bool cond, const char *name)
{
	std::printf("%s: %s\n", cond ? "ok" : "FAIL", name);
	if (!cond)
		failures++;
}

} // namespace

// Out-of-line stubs for the storage hooks LauncherAccounts.cpp references.
// (Declared in platform/Storage.h, defined here so the test links alone:
// the reader only uses them for its path-probing half, which the parser
// checks below never touch.)
namespace PlatformStorage
{
bool exists(const std::string &) { return false; }
std::string join(const std::string &base, const std::string &child) { return base + "/" + child; }
bool readFile(const std::string &, std::vector<unsigned char> &) { return false; }
} // namespace PlatformStorage

namespace
{
// One realistic PrismLauncher file: an Offline entry first (skipped), then
// the MSA account shaped exactly like AccountData::saveState writes it
// (MultiMC heritage, formatVersion 3).
const char *kPrismDocument = R"json({
  "formatVersion": 3,
  "accounts": [
    {
      "type": "Offline",
      "profile": {
        "id": "00000000000000000000000000000000",
        "name": "LocalPlayer"
      }
    },
    {
      "type": "MSA",
      "msa-client-id": "c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb",
      "msa": {
        "iat": 1750000000,
        "exp": 1750003600,
        "token": "msa-access-token",
        "refresh_token": "M.R3_BAY.imported-refresh"
      },
      "ygg": {
        "iat": 1750003600,
        "exp": 1750086400,
        "token": "minecraft-access-token",
        "extra": {
          "userName": "Notch",
          "clientToken": "launcher-client-token"
        }
      },
      "profile": {
        "id": "069a79f444e94726a5befca90e38aaf5",
        "name": "Notch",
        "capes": []
      },
      "entitlement": {
        "canPlayMinecraft": true,
        "ownsMinecraft": true
      },
      "active": true
    }
  ]
})json";

const char *kTwoMsas = R"json({
  "formatVersion": 3,
  "accounts": [
    {
      "type": "MSA",
      "msa-client-id": "first-client",
      "msa": { "refresh_token": "first-refresh" },
      "ygg": { "iat": 1000, "exp": 2000, "token": "first-token" },
      "profile": { "id": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "name": "First" }
    },
    {
      "type": "MSA",
      "msa-client-id": "second-client",
      "msa": { "refresh_token": "second-refresh" },
      "ygg": { "iat": 1000, "exp": 3000, "token": "second-token" },
      "profile": { "id": "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", "name": "Second" }
    }
  ]
})json";

// The import always takes the first usable MSA entry, even when the launcher
// flagged a later account active.
const char *kFirstWinsOverActive = R"json({
  "formatVersion": 3,
  "accounts": [
    {
      "type": "MSA",
      "ygg": { "iat": 1000, "exp": 2000, "token": "first-token" },
      "profile": { "id": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "name": "First" }
    },
    {
      "type": "MSA",
      "ygg": { "iat": 1000, "exp": 3000, "token": "second-token" },
      "profile": { "id": "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", "name": "Second" },
      "active": true
    }
  ]
})json";

// The shape the reported PrismLauncher file has: the MSA account above two
// Offline profiles, with "active" flagging one of the offline ones. The
// import must still land on the MSA entry.
const char *kMsaAboveActiveOffline = R"json({
  "formatVersion": 3,
  "accounts": [
    {
      "type": "MSA",
      "msa-client-id": "c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb",
      "msa": { "refresh_token": "online-refresh" },
      "ygg": { "iat": 1000, "exp": 2000, "token": "online-token" },
      "profile": { "id": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "name": "merluzadefilet" },
      "entitlement": { "canPlayMinecraft": true, "ownsMinecraft": true }
    },
    {
      "type": "Offline",
      "ygg": { "token": "0" },
      "profile": { "id": "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", "name": "PC" }
    },
    {
      "type": "Offline",
      "active": true,
      "ygg": { "token": "0" },
      "profile": { "id": "cccccccccccccccccccccccccccccccc", "name": "erluzaaa" }
    }
  ]
})json";

const char *kDashedUuid = R"json({
  "formatVersion": 3,
  "accounts": [
    {
      "type": "MSA",
      "ygg": { "token": "dashed-token" },
      "profile": { "id": "069a79f4-44e9-4726-a5be-fca90e38aaf5", "name": "Dashed" }
    }
  ]
})json";

const char *kIatFallback = R"json({
  "formatVersion": 3,
  "accounts": [
    {
      "type": "MSA",
      "ygg": { "iat": 1000, "token": "issued-token" },
      "profile": { "id": "cccccccccccccccccccccccccccccccc", "name": "Issued" }
    }
  ]
})json";

const char *kDenied = R"json({
  "formatVersion": 3,
  "accounts": [
    {
      "type": "MSA",
      "ygg": { "iat": 1000, "exp": 2000, "token": "denied-token" },
      "profile": { "id": "dddddddddddddddddddddddddddddddd", "name": "Denied" },
      "entitlement": { "canPlayMinecraft": false, "ownsMinecraft": false }
    }
  ]
})json";

const char *kNoYggToken = R"json({
  "formatVersion": 3,
  "accounts": [
    {
      "type": "MSA",
      "profile": { "id": "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", "name": "Tokenless" }
    }
  ]
})json";
} // namespace

int main()
{
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(LauncherAccounts::parseAccountList(kPrismDocument, imported, error),
		      "prism document parses");
		check(imported.username == "Notch", "profile name");
		check(imported.uuid == "069a79f444e94726a5befca90e38aaf5", "undashed profile id");
		check(imported.mcAccessToken == "minecraft-access-token", "minecraft access token");
		check(imported.msaRefreshToken == "M.R3_BAY.imported-refresh", "msa refresh token");
		check(imported.msaClientId == "c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb", "msa client id");
		check(imported.mcTokenExpiresMs == 1750086400LL * 1000 - 300000, "expiry from exp seconds");
		check(imported.source.empty(), "direct parse leaves source empty");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(LauncherAccounts::parseAccountList(kTwoMsas, imported, error),
		      "two-account list parses");
		check(imported.username == "First" && imported.msaRefreshToken == "first-refresh",
		      "first usable entry wins without an active flag");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(LauncherAccounts::parseAccountList(kFirstWinsOverActive, imported, error),
		      "list with a later active entry parses");
		check(imported.username == "First" && imported.mcAccessToken == "first-token",
		      "first usable entry wins over the active flag");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(LauncherAccounts::parseAccountList(kMsaAboveActiveOffline, imported, error),
		      "MSA above an active Offline profile parses");
		check(imported.username == "merluzadefilet" && imported.msaRefreshToken == "online-refresh",
		      "first MSA wins even when an offline profile is active");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(LauncherAccounts::parseAccountList(kDashedUuid, imported, error),
		      "dashed profile id parses");
		check(imported.uuid == "069a79f444e94726a5befca90e38aaf5", "dashed profile id normalized");
		check(imported.mcTokenExpiresMs == 0, "token without dates stays unexpired-unknown");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(LauncherAccounts::parseAccountList(kIatFallback, imported, error),
		      "missing exp falls back to iat");
		check(imported.mcTokenExpiresMs == (1000LL + 86400) * 1000 - 300000, "24h lifetime from iat");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(!LauncherAccounts::parseAccountList(kDenied, imported, error),
		      "entitlement-denied account rejected");
		check(!error.empty(), "denied account error message");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(!LauncherAccounts::parseAccountList(kNoYggToken, imported, error),
		      "entry without a minecraft token rejected");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(!LauncherAccounts::parseAccountList("{ not json", imported, error),
		      "malformed document rejected");
		check(!error.empty(), "malformed document error message");
	}
	{
		ImportedLauncherAccount imported;
		std::string error;
		check(!LauncherAccounts::parseAccountList("{\"formatVersion\": 3}", imported, error),
		      "document without an account list rejected");
	}

	std::printf(failures == 0 ? "ALL PASS\n" : "FAILURES: %d\n", failures);
	return failures == 0 ? 0 : 1;
}
