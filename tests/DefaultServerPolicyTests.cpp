#include "platform/DefaultServerPolicy.h"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

#define EXPECT_TRUE(cond) \
    do \
    { \
        if (!(cond)) \
        { \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #cond << "\n"; \
            return 1; \
        } \
    } while (0)

#define EXPECT_EQ(a, b) \
    do \
    { \
        if ((a) != (b)) \
        { \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ \
                      << ": expected " << (b) << ", got " << (a) << "\n"; \
            return 1; \
        } \
    } while (0)

namespace
{
struct FakeServerEntry
{
    std::string name;
    std::string host;
    int version = 29;
};

void applyDefault(std::vector<std::shared_ptr<FakeServerEntry>> &entries)
{
    DefaultServerPolicy::ensureDefaultServer(
        entries,
        []() {
            return std::make_shared<FakeServerEntry>(FakeServerEntry{
                DefaultServerPolicy::kDefaultServerName,
                DefaultServerPolicy::kDefaultServerHost,
                29});
        },
        [](const std::shared_ptr<FakeServerEntry> &entry) -> std::string_view {
            return entry != nullptr ? std::string_view(entry->host) : std::string_view{};
        });
}
} // namespace

int main()
{
    EXPECT_EQ(std::string(DefaultServerPolicy::kDefaultServerName), std::string("OCH Survival Server"));
    EXPECT_EQ(std::string(DefaultServerPolicy::kDefaultServerHost), std::string("wambaes.zentexnode.com:8116"));

    // Host matching ignores case and surrounding whitespace, while preserving distinct ports.
    EXPECT_TRUE(DefaultServerPolicy::isDefaultServerHost("wambaes.zentexnode.com:8116"));
    EXPECT_TRUE(DefaultServerPolicy::isDefaultServerHost("  Wambaes.ZentexNode.COM:8116  "));
    EXPECT_TRUE(!DefaultServerPolicy::isDefaultServerHost("wambaes.zentexnode.com"));
    EXPECT_TRUE(!DefaultServerPolicy::isDefaultServerHost("wambaes.zentexnode.com:25565"));

    // Brand-new save (empty list / no servers.dat yet) receives OCH Survival Server at slot 0.
    {
        std::vector<std::shared_ptr<FakeServerEntry>> list;
        applyDefault(list);
        EXPECT_EQ(list.size(), static_cast<std::size_t>(1));
        EXPECT_EQ(list[0]->name, std::string("OCH Survival Server"));
        EXPECT_EQ(list[0]->host, std::string("wambaes.zentexnode.com:8116"));
        EXPECT_EQ(list[0]->version, 29);
    }

    // Existing servers.dat from another version keeps user entries and inserts default at slot 0.
    {
        std::vector<std::shared_ptr<FakeServerEntry>> list = {
            std::make_shared<FakeServerEntry>(FakeServerEntry{"OC Heritage Community Server", "ut03.holy.gg:25623", 0}),
            std::make_shared<FakeServerEntry>(FakeServerEntry{"Local LAN", "192.168.1.50:25565", 29}),
        };
        applyDefault(list);
        EXPECT_EQ(list.size(), static_cast<std::size_t>(3));
        EXPECT_EQ(list[0]->name, std::string("OCH Survival Server"));
        EXPECT_EQ(list[0]->host, std::string("wambaes.zentexnode.com:8116"));
        EXPECT_EQ(list[1]->host, std::string("ut03.holy.gg:25623"));
        EXPECT_EQ(list[2]->host, std::string("192.168.1.50:25565"));
    }

    // Existing entry matching default host is promoted to slot 0 without duplication and keeps its fields.
    {
        std::vector<std::shared_ptr<FakeServerEntry>> list = {
            std::make_shared<FakeServerEntry>(FakeServerEntry{"First", "example.org:25565", 29}),
            std::make_shared<FakeServerEntry>(FakeServerEntry{"Second", "play.example.org:25565", 29}),
            std::make_shared<FakeServerEntry>(FakeServerEntry{"My OCH Entry", "WAMBAES.zentexnode.com:8116", 0}),
        };
        applyDefault(list);
        EXPECT_EQ(list.size(), static_cast<std::size_t>(3));
        EXPECT_EQ(list[0]->name, std::string("My OCH Entry"));
        EXPECT_EQ(list[0]->host, std::string("WAMBAES.zentexnode.com:8116"));
        EXPECT_EQ(list[0]->version, 0);
        EXPECT_EQ(list[1]->host, std::string("example.org:25565"));
        EXPECT_EQ(list[2]->host, std::string("play.example.org:25565"));
    }

    std::cout << "DefaultServerPolicyTests passed\n";
    return 0;
}
