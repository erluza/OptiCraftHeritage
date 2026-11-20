#include "NewFeatures.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "Block.h"
#include "CraftingManager.h"
#include "EnumArmorMaterial.h"
#include "EnumToolMaterial.h"
#include "FurnaceRecipes.h"
#include "GameResources.h"
#include "Item.h"
#include "ItemBlock.h"
#include "ItemArmor.h"
#include "ItemAxe.h"
#include "ItemHoe.h"
#include "ItemPickaxe.h"
#include "ItemSpade.h"
#include "ItemSpear.h"
#include "ItemSword.h"
#include "ItemStack.h"
#include "Material.h"
#include "Minecraft.h"
#include "NewFeatureBed.h"
#include "NewFeatureBedItem.h"
#include "NewFeatureBlock.h"
#include "NewFeatureCutout.h"
#include "NewFeatureGlass.h"
#include "NewFeatureSign.h"
#include "NewFeatureSignItem.h"
#include "NewFeatureStairDisplay.h"
#include "NewFeatureStairDisplayItem.h"
#include "NewFeatureStairs.h"
#include "NewFeatureTintedGlass.h"
#include "NewFeaturesData.h"
#include "RenderEngine.h"
#include "World.h"
#include "WorldInfo.h"
#include "java/BufferedImage.h"
#include "java/File.h"
#include "platform/Log.h"
#include "platform/Storage.h"
#include "platform/storage/PakArchive.h"
#include "stb_image.h"
#if PLATFORM_PS2
#include "ps2/storage/assets/Ps2Assets.h"
#endif

namespace
{
std::vector<Block *> s_blocks;
bool s_registered = false;
bool s_itemsRegistered = false;
bool s_assetsAttempted = false;
bool s_assetsReady = false;
int s_textureId = -1;
int s_texture2Id = -1;
int s_bedTextureId = -1;
int s_itemTextureId = -1;
int s_merchantTextureId = -1;
int s_signTextureIds[12] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
int s_armorTextureIds[4] = {-1, -1, -1, -1};
Item *s_craftItems[kNewFeatureCraftItemCount] = {};
bool s_xrayBlock[Block::BLOCK_REGISTRY_SIZE] = {};
bool s_xrayTableBuilt = false;
const char *const kSignKeys[12] = {
    "acacia", "bamboo", "birch", "cherry", "crimson", "dark_oak",
    "jungle", "mangrove", "pale_oak", "poplar", "spruce", "warped",
};
const char *const kArmorKeys[4] = {"copper_1", "copper_2", "netherite_1", "netherite_2"};

Item *findCraftItem(const char *key)
{
    for (int i = 0; i < kNewFeatureCraftItemCount; ++i)
        if (s_craftItems[i] != nullptr && std::strcmp(kNewFeatureCraftItemDefs[i].key, key) == 0)
            return s_craftItems[i];
    return nullptr;
}

// The X-Ray renderer probes this once per block face during a full chunk
// rebuild, so it must be a table lookup rather than a scan of all 360 defs.
void buildXrayTable()
{
    if (s_xrayTableBuilt)
        return;
    s_xrayTableBuilt = true;

    std::fill(s_xrayBlock, s_xrayBlock + Block::BLOCK_REGISTRY_SIZE, false);

    Block *vanillaOres[] = {
        Block::oreCoal, Block::oreIron, Block::oreGold, Block::oreDiamond,
        Block::oreRedstone, Block::oreRedstoneGlowing, Block::oreLapis,
        Block::oreCopper, Block::ancientDebris,
    };
    for (Block *ore : vanillaOres)
    {
        if (ore != nullptr && ore->blockID >= 0 && ore->blockID < Block::BLOCK_REGISTRY_SIZE)
            s_xrayBlock[ore->blockID] = true;
    }

    for (int i = 0; i < kNewFeatureDefCount; ++i)
    {
        const NewFeatureDef &def = kNewFeatureDefs[i];
        const std::size_t length = std::strlen(def.key);
        if ((length >= 4 && std::strcmp(def.key + length - 4, "_ore") == 0) ||
            std::strcmp(def.key, "ancient_debris") == 0)
        {
            if (def.id >= 0 && def.id < Block::BLOCK_REGISTRY_SIZE)
                s_xrayBlock[def.id] = true;
        }
    }
}

// Uploads one PNG from the pak. Returns the texture id, or -1.
int loadPng(RenderEngine *engine, PakArchive &pak, const std::string &key)
{
    const PakArchive::Entry *entry = pak.find(key);
    if (entry == nullptr)
        return -1;

    std::vector<unsigned char> bytes(entry->size);
    if (!pak.read(*entry, 0, bytes.data(), entry->size) || bytes.empty())
        return -1;

    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char *raw = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                                               &width, &height, &channels, 4);
    if (raw == nullptr || width <= 0 || height <= 0)
    {
        if (raw != nullptr)
            stbi_image_free(raw);
        return -1;
    }

    try
    {
        const std::size_t byteCount = BufferedImage::checkedRgbaByteCount(width, height);
        std::unique_ptr<unsigned char[]> pixels(new unsigned char[byteCount]);
        std::memcpy(pixels.get(), raw, byteCount);
        stbi_image_free(raw);
        BufferedImage image(width, height, std::move(pixels));
        return engine->allocateAndSetupTexture(&image);
    }
    catch (...)
    {
        stbi_image_free(raw);
        return -1;
    }
}

bool loadExternalAssets(RenderEngine *engine)
{
    std::vector<std::string> candidates;
#if PLATFORM_PS2
    // The install folder, not the save target: a memory-card save still loads
    // the pak that sits beside the ELF/assets.pak.
    const std::string installDir = Ps2Assets::installDir();
    if (!installDir.empty())
        candidates.push_back(PlatformStorage::join(installDir, "newfeatures.pak"));
#else
    // Desktop/console installs keep the pak beside the executable. The save
    // directory alone is not enough on PC, where .minecraft lives next to the
    // ELF and the pak ships at the install root.
    const std::string exeDir = GameResources::getExeDir();
    if (!exeDir.empty())
        candidates.push_back(PlatformStorage::join(exeDir, "newfeatures.pak"));
#endif
    File *dir = Minecraft::getMinecraftDir();
    if (dir != nullptr)
        candidates.push_back(PlatformStorage::join(dir->toString(), "newfeatures.pak"));

    PakArchive pak;
    std::string path;
    for (const std::string &candidate : candidates)
    {
        if (pak.open(candidate))
        {
            path = candidate;
            break;
        }
    }
    if (path.empty())
    {
        MC_LOG_WARN("newfeatures", "missing newfeatures.pak beside the ELF\n");
        return false;
    }

    s_textureId = loadPng(engine, pak, "assets/newfeatures.png");
    s_texture2Id = loadPng(engine, pak, "assets/newfeatures2.png");
    s_bedTextureId = loadPng(engine, pak, "assets/newfeatures_beds.png");
    s_itemTextureId = loadPng(engine, pak, "assets/newfeatures_items.png");
    s_merchantTextureId = loadPng(engine, pak, "assets/gui/merchant.png");
    for (int i = 0; i < 12; ++i)
        s_signTextureIds[i] = loadPng(engine, pak, std::string("assets/signs/") + kSignKeys[i] + ".png");
    for (int i = 0; i < 4; ++i)
        s_armorTextureIds[i] = loadPng(engine, pak, std::string("assets/armor/") + kArmorKeys[i] + ".png");

    bool ready = s_textureId > 0 && s_texture2Id > 0 && s_bedTextureId > 0 && s_itemTextureId > 0;
    for (int i = 0; i < 12; ++i)
        ready = ready && s_signTextureIds[i] > 0;
    // Armor overlays are optional: if one texture fails to upload, the armor
    // items still work and only the worn overlay is skipped.

    MC_LOG_INFO("newfeatures", "atlas=%d atlas2=%d beds=%d items=%d merchant=%d signs=%d armor=%d (%s)\n",
                s_textureId, s_texture2Id, s_bedTextureId, s_itemTextureId,
                s_merchantTextureId, s_signTextureIds[0], s_armorTextureIds[0], path.c_str());
    return ready;
}
}

namespace NewFeatures
{
void registerBlocks()
{
    if (s_registered || Material::rock == nullptr)
        return;
    s_registered = true;
    s_xrayTableBuilt = false;
    s_blocks.reserve(kNewFeatureDefCount);

    // Four display blocks own the stair inventory icons. They deliberately do
    // not enter s_blocks: the creative page adds their item stacks with the
    // per-stair damage instead of the generic block item. Block::setBlockName
    // stores the pointer, so these must stay alive for the process lifetime.
    static const char *const kStairDisplayNames[] = {
        "stair_display_0", "stair_display_1", "stair_display_2", "stair_display_3"
    };
    for (int i = 0; i < kNewFeatureStairDisplayCount; ++i)
        new NewFeatureStairDisplay(kNewFeatureStairDisplayIds[i], kStairDisplayNames[i]);

    for (int i = 0; i < kNewFeatureDefCount; ++i)
    {
        const NewFeatureDef &def = kNewFeatureDefs[i];
        Material *mat = def.material == 1 ? Material::leaves
                      : def.material == 2 ? Material::glass
                      : def.material == 3 ? Material::wood
                      : Material::rock;
        StepSound *sound = def.material == 1 ? Block::soundGrassFootstep
                          : def.material == 2 ? Block::soundGlassFootstep
                          : def.material == 3 ? Block::soundWoodFootstep
                          : Block::soundStoneFootstep;
        const char *atlas = def.textureSet == 3 ? "/newfeatures2.png" : "/newfeatures.png";
        if (def.kind == 1)
        {
            s_blocks.push_back(new NewFeatureCutout(def.id, def.tile, mat, def.key,
                                                    def.hardness, def.resistance,
                                                    sound, def.light, atlas));
        }
        else if (def.kind == 2)
        {
            s_blocks.push_back(new NewFeatureGlass(def.id, def.tile, def.key,
                                                   def.hardness, def.resistance,
                                                   def.light, atlas));
        }
        else if (def.kind == 3)
        {
            s_blocks.push_back(new NewFeatureTintedGlass(def.id, def.tile, def.key,
                                                         def.hardness, def.resistance));
        }
        else if (def.kind == 4)
        {
            s_blocks.push_back(new NewFeatureBed(def.id, def.tile, def.itemId, def.key));
        }
        else if (def.kind == 5 || def.kind == 6)
        {
            s_blocks.push_back(new NewFeatureSign(def.id, def.kind == 5, def.variant,
                                                  def.itemId, def.tile, def.key));
        }
        else if (def.kind == 7)
        {
            Block *model = def.material == 3 ? Block::planks : Block::stone;
            StepSound *stairSound = def.material == 3 ? Block::soundWoodFootstep
                                  : def.material == 4 ? Block::soundMetalFootstep
                                  : Block::soundStoneFootstep;
            s_blocks.push_back(new NewFeatureStairs(def.id, def.tile, def.topTile,
                                                    def.bottomTile, model, stairSound,
                                                    def.key, def.hardness, def.resistance,
                                                    def.itemId, def.variant));
        }
        else if (std::strcmp(def.key, "copper_ore") == 0)
        {
            // Copper is the one New Feature ore that already exists in the
            // Overworld: give it an ore drop and expose the block pointer for
            // world generation and the pickaxe harvest check.
            Block *ore = new NewFeatureCopperOre(def.id, def.tile, def.topTile, def.bottomTile,
                                           mat, def.key, def.hardness, def.resistance,
                                           sound, def.light, atlas);
            s_blocks.push_back(ore);
            Block::oreCopper = ore;
        }
        else
        {
            Block *block = new NewFeatureBlock(def.id, def.tile, def.topTile, def.bottomTile,
                                               mat, def.key, def.hardness, def.resistance,
                                               sound, def.light, atlas);
            s_blocks.push_back(block);
            if (std::strcmp(def.key, "ancient_debris") == 0)
                Block::ancientDebris = block;
            else if (std::strcmp(def.key, "netherite_block") == 0)
                Block::netheriteBlock = block;
        }
    }

    // All block pointers are set now; force the render lookup table to be
    // rebuilt even if an early probe built a partial one during registration.
    s_xrayTableBuilt = false;
    buildXrayTable();
}

void loadAssets(RenderEngine *engine)
{
    if (s_assetsAttempted || engine == nullptr)
        return;
    s_assetsAttempted = true;
    s_assetsReady = loadExternalAssets(engine);
}

void registerItems()
{
    if (s_itemsRegistered)
        return;
    s_itemsRegistered = true;

    for (int i = 0; i < kNewFeatureItemDefCount; ++i)
    {
        const NewFeatureItemDef &def = kNewFeatureItemDefs[i];
        if (def.kind == 0)
            new NewFeatureBedItem(def.id, def.blockId, def.icon, def.key);
        else
            new NewFeatureSignItem(def.id, def.blockId, def.wallBlockId, def.icon, def.key);
    }

    // The automatic ItemBlock pass skipped these ids in Block::initialize.
    for (int i = 0; i < kNewFeatureStairDisplayCount; ++i)
    {
        const int_t displayId = kNewFeatureStairDisplayIds[i];
        new NewFeatureStairDisplayItem(displayId - 256, displayId);
    }

    // Atlas-2 full blocks use their block id as the item id. That id is above
    // the vanilla item namespace, so the ItemBlock objects are created here
    // instead of the 0..255 automatic pass. ItemBlock's blockID field points
    // back at the real block, keeping placement and 3D inventory rendering.
    for (int i = 0; i < kNewFeatureDefCount; ++i)
    {
        const NewFeatureDef &def = kNewFeatureDefs[i];
        if (def.textureSet == 3 && def.kind <= 3)
            new ItemBlock(def.id - 256);
    }

    // Main copper/netherite items. The internal ids are above the bed/sign
    // range, so their shifted item ids do not collide with vanilla items.
    for (int i = 0; i < kNewFeatureCraftItemCount; ++i)
    {
        const NewFeatureCraftItemDef &def = kNewFeatureCraftItemDefs[i];
        const EnumToolMaterial toolMaterial = def.material == 0
            ? EnumToolMaterial::COPPER : EnumToolMaterial::NETHERITE;
        const EnumArmorMaterial armorMaterial = def.material == 0
            ? EnumArmorMaterial::COPPER : EnumArmorMaterial::NETHERITE;
        Item *item = nullptr;
        switch (def.kind)
        {
        case 0: item = new Item(def.id); break;
        case 1: item = new ItemSword(def.id, toolMaterial); break;
        case 2: item = new ItemPickaxe(def.id, toolMaterial); break;
        case 3: item = new ItemAxe(def.id, toolMaterial); break;
        case 4: item = new ItemSpade(def.id, toolMaterial); break;
        case 5: item = new ItemHoe(def.id, toolMaterial); break;
        case 6:
        case 7:
        case 8:
        case 9:
            item = new ItemArmor(def.id, armorMaterial,
                                  def.material == 0 ? 5 : 6, def.kind - 6);
            break;
        case 10: item = new ItemSpear(def.id, toolMaterial); break;
        default: break;
        }
        if (item == nullptr)
            continue;
        item->setTextureFile("/newfeatures_items.png");
        item->setIconIndex(def.icon);
        item->setItemName(def.key);
        s_craftItems[i] = item;
    }
}

void addRecipes(CraftingManager *manager)
{
    if (manager == nullptr)
        return;
    registerBlocks();
    registerItems();
    if (s_blocks.size() < kNewFeatureDefCount)
        return;

    Block *cinnabar = s_blocks[0];
    Block *polishedCinnabar = s_blocks[1];
    Block *cinnabarBricks = s_blocks[2];
    Block *chiseledCinnabar = s_blocks[3];
    Block *sulfur = s_blocks[4];
    Block *polishedSulfur = s_blocks[5];
    Block *sulfurBricks = s_blocks[6];
    Block *chiseledSulfur = s_blocks[7];
    Block *resinBlock = s_blocks[8];
    Block *resinBricks = s_blocks[9];

    // Vanilla-material stand-ins keep the set obtainable in survival without
    // adding new ore/item chains to the 1.2.5 item registry.
    manager->addRecipe(new ItemStack(cinnabar, 1), { "###", "###", "###", '#', Item::redstone });
    manager->addRecipe(new ItemStack(polishedCinnabar, 4), { "##", "##", '#', cinnabar });
    manager->addRecipe(new ItemStack(cinnabarBricks, 4), { "##", "##", '#', polishedCinnabar });
    manager->addShapelessRecipe(new ItemStack(chiseledCinnabar, 1), { cinnabarBricks, cinnabarBricks });

    manager->addRecipe(new ItemStack(sulfur, 1), { "###", "###", "###", '#', Item::gunpowder });
    manager->addRecipe(new ItemStack(polishedSulfur, 4), { "##", "##", '#', sulfur });
    manager->addRecipe(new ItemStack(sulfurBricks, 4), { "##", "##", '#', polishedSulfur });
    manager->addShapelessRecipe(new ItemStack(chiseledSulfur, 1), { sulfurBricks, sulfurBricks });

    manager->addRecipe(new ItemStack(resinBlock, 1), { "###", "###", "###", '#', Item::slimeBall });
    manager->addRecipe(new ItemStack(resinBricks, 4), { "##", "##", '#', resinBlock });

    // Copper/netherite item chain. Patterns mirror 26.3 where the 1.2.5
    // crafting table can express them; netherite gear uses the diamond piece
    // plus one ingot because this version has no smithing table.
    Item *copperIngot = findCraftItem("copper_ingot");
    Item *copperNugget = findCraftItem("copper_nugget");
    Item *rawCopper = findCraftItem("raw_copper");
    Item *copperSword = findCraftItem("copper_sword");
    Item *copperPickaxe = findCraftItem("copper_pickaxe");
    Item *copperAxe = findCraftItem("copper_axe");
    Item *copperShovel = findCraftItem("copper_shovel");
    Item *copperHoe = findCraftItem("copper_hoe");
    Item *copperHelmet = findCraftItem("copper_helmet");
    Item *copperChestplate = findCraftItem("copper_chestplate");
    Item *copperLeggings = findCraftItem("copper_leggings");
    Item *copperBoots = findCraftItem("copper_boots");
    Item *copperSpear = findCraftItem("copper_spear");
    Item *netheriteScrap = findCraftItem("netherite_scrap");
    Item *netheriteIngot = findCraftItem("netherite_ingot");
    Item *netheriteSword = findCraftItem("netherite_sword");
    Item *netheritePickaxe = findCraftItem("netherite_pickaxe");
    Item *netheriteAxe = findCraftItem("netherite_axe");
    Item *netheriteShovel = findCraftItem("netherite_shovel");
    Item *netheriteHoe = findCraftItem("netherite_hoe");
    Item *netheriteHelmet = findCraftItem("netherite_helmet");
    Item *netheriteChestplate = findCraftItem("netherite_chestplate");
    Item *netheriteLeggings = findCraftItem("netherite_leggings");
    Item *netheriteBoots = findCraftItem("netherite_boots");
    Item *netheriteSpear = findCraftItem("netherite_spear");

    Block *copperBlock = Block::blocksList[190];
    Block *ancientDebris = Block::blocksList[203];
    Block *netheriteBlock = Block::blocksList[204];

    if (copperIngot != nullptr && copperNugget != nullptr && copperBlock != nullptr)
    {
        manager->addShapelessRecipe(new ItemStack(copperIngot, 9), { copperBlock });
        manager->addRecipe(new ItemStack(copperBlock, 1), { "###", "###", "###", '#', copperIngot });
        manager->addShapelessRecipe(new ItemStack(copperNugget, 9), { copperIngot });
        manager->addRecipe(new ItemStack(copperIngot, 1), { "###", "###", "###", '#', copperNugget });
    }

    // 26.3 copper building recipes, limited to the blocks this set has:
    // cut copper, stairs, grate and the base bulb. Chiseled copper needs cut
    // copper slabs, which are not part of the 360-block table.
    Block *rawCopperBlock = Block::blocksList[2109];
    if (rawCopper != nullptr && rawCopperBlock != nullptr)
    {
        manager->addRecipe(new ItemStack(rawCopperBlock, 1), { "###", "###", "###", '#', rawCopper });
        manager->addShapelessRecipe(new ItemStack(rawCopper, 9), { rawCopperBlock });
    }

    auto addCopperFamily = [&](Block *copper, Block *cut, Block *grate,
                               int_t stairItemId, int_t stairDamage)
    {
        if (copper != nullptr && cut != nullptr)
        {
            manager->addRecipe(new ItemStack(cut, 4), { "##", "##", '#', copper });
            manager->addRecipe(new ItemStack(stairItemId, 4, stairDamage),
                               { "#  ", "## ", "###", '#', cut });
        }
        if (copper != nullptr && grate != nullptr)
        {
            manager->addRecipe(new ItemStack(grate, 4), { " M ", "M M", " M ", 'M', copper });
        }
    };

    addCopperFamily(Block::blocksList[190], Block::blocksList[194], Block::blocksList[196], 169, 4);
    addCopperFamily(Block::blocksList[191], Block::blocksList[2096], Block::blocksList[2102], 169, 5);
    addCopperFamily(Block::blocksList[192], Block::blocksList[2097], Block::blocksList[2103], 169, 7);
    addCopperFamily(Block::blocksList[193], Block::blocksList[2098], Block::blocksList[2104], 169, 6);

    if (copperBlock != nullptr && Block::blocksList[197] != nullptr)
    {
        manager->addRecipe(new ItemStack(Block::blocksList[197], 4),
                           { " C ", "CBC", " R ",
                             'C', copperBlock, 'B', Item::blazeRod, 'R', Item::redstone });
    }

    if (copperIngot != nullptr)
    {
        manager->addRecipe(new ItemStack(copperSword, 1), { "X", "X", "#", 'X', copperIngot, '#', Item::stick });
        manager->addRecipe(new ItemStack(copperPickaxe, 1), { "XXX", " # ", " # ", 'X', copperIngot, '#', Item::stick });
        manager->addRecipe(new ItemStack(copperAxe, 1), { "XX", "X#", " #", 'X', copperIngot, '#', Item::stick });
        manager->addRecipe(new ItemStack(copperShovel, 1), { "X", "#", "#", 'X', copperIngot, '#', Item::stick });
        manager->addRecipe(new ItemStack(copperHoe, 1), { "XX", " #", " #", 'X', copperIngot, '#', Item::stick });
        manager->addRecipe(new ItemStack(copperSpear, 1), { "  X", " # ", "#  ", 'X', copperIngot, '#', Item::stick });
        manager->addRecipe(new ItemStack(copperHelmet, 1), { "XXX", "X X", 'X', copperIngot });
        manager->addRecipe(new ItemStack(copperChestplate, 1), { "X X", "XXX", "XXX", 'X', copperIngot });
        manager->addRecipe(new ItemStack(copperLeggings, 1), { "XXX", "X X", "X X", 'X', copperIngot });
        manager->addRecipe(new ItemStack(copperBoots, 1), { "X X", "X X", 'X', copperIngot });
    }

    if (netheriteIngot != nullptr && netheriteBlock != nullptr && netheriteScrap != nullptr)
    {
        manager->addShapelessRecipe(new ItemStack(netheriteIngot, 1),
            { netheriteScrap, netheriteScrap, netheriteScrap, netheriteScrap,
              Item::ingotGold, Item::ingotGold, Item::ingotGold, Item::ingotGold });
        manager->addRecipe(new ItemStack(netheriteBlock, 1), { "###", "###", "###", '#', netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheriteIngot, 9), { netheriteBlock });
    }

    if (netheriteIngot != nullptr)
    {
        manager->addShapelessRecipe(new ItemStack(netheriteSword, 1), { Item::swordDiamond, netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheritePickaxe, 1), { Item::pickaxeDiamond, netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheriteAxe, 1), { Item::axeDiamond, netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheriteShovel, 1), { Item::shovelDiamond, netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheriteHoe, 1), { Item::hoeDiamond, netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheriteHelmet, 1), { Item::helmetDiamond, netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheriteChestplate, 1), { Item::plateDiamond, netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheriteLeggings, 1), { Item::legsDiamond, netheriteIngot });
        manager->addShapelessRecipe(new ItemStack(netheriteBoots, 1), { Item::bootsDiamond, netheriteIngot });
        manager->addRecipe(new ItemStack(netheriteSpear, 1), { "  X", " # ", "#  ", 'X', netheriteIngot, '#', Item::stick });
    }

    if (rawCopper != nullptr && copperIngot != nullptr)
        FurnaceRecipes::smelting()->addSmelting(rawCopper->shiftedIndex, new ItemStack(copperIngot));
    if (Block::oreCopper != nullptr && copperIngot != nullptr)
        FurnaceRecipes::smelting()->addSmelting(Block::oreCopper->blockID, new ItemStack(copperIngot));
    if (ancientDebris != nullptr && netheriteScrap != nullptr)
        FurnaceRecipes::smelting()->addSmelting(ancientDebris->blockID, new ItemStack(netheriteScrap));
}

bool available()
{
    return s_assetsReady;
}

int rawCopperItemId()
{
    Item *item = findCraftItem("raw_copper");
    return item != nullptr ? item->shiftedIndex : 0;
}

int textureId()
{
    return s_textureId;
}

int merchantTextureId()
{
    return s_merchantTextureId;
}

int textureId2()
{
    return s_texture2Id;
}

bool usesSecondAtlas(int blockID)
{
    // All Atlas-2 full cubes are allocated contiguously by the generator.
    return blockID >= kNewFeatureAtlas2FirstId && blockID <= kNewFeatureAtlas2LastId;
}

int textureIdForBlock(Block *block)
{
    if (block == nullptr || !isNewFeatureBlock(block->blockID))
        return -1;
    return usesSecondAtlas(block->blockID) ? s_texture2Id : s_textureId;
}

int bedTextureId()
{
    return s_bedTextureId;
}

int itemTextureId()
{
    return s_itemTextureId;
}

int armorTextureForRenderIndex(int renderIndex, bool leggings)
{
    if (renderIndex < 5 || renderIndex > 6)
        return -1;
    const int index = (renderIndex - 5) * 2 + (leggings ? 1 : 0);
    return s_armorTextureIds[index];
}

int signTextureForBlock(int blockID)
{
    if (blockID < 142 || blockID > 165)
        return -1;
    return s_signTextureIds[(blockID - 142) / 2];
}

int textureForBlock(RenderEngine *engine, Block *block)
{
    if (block == nullptr)
        return -1;
    if (isNewFeatureBlock(block->blockID))
        return available() ? (usesSecondAtlas(block->blockID) ? s_texture2Id : s_textureId) : -1;
    if (engine == nullptr)
        return -1;
    return engine->getTexture(block->getTextureFile());
}

int textureForItem(RenderEngine *engine, Item *item)
{
    if (item == nullptr)
        return -1;
    if (std::strcmp(item->getTextureFile(), "/gui/items.png") != 0)
        return available() ? s_itemTextureId : -1;
    if (engine == nullptr)
        return -1;
    return engine->getTexture(item->getTextureFile());
}


const std::vector<Block *> &blocks()
{
    return s_blocks;
}

bool isNewFeatureBlock(int blockId)
{
    return (blockId >= 125 && blockId <= 169) ||
           (blockId >= FIRST_BLOCK_ID && blockId <= 254) ||
           (blockId >= 300 && blockId <= 355) ||
           (blockId >= kNewFeatureAtlas2FirstId && blockId <= kNewFeatureAtlas2LastId);
}

const NewFeatureDef *findDef(int blockId)
{
    for (int i = 0; i < kNewFeatureDefCount; ++i)
        if (kNewFeatureDefs[i].id == blockId)
            return &kNewFeatureDefs[i];
    return nullptr;
}

bool isPlainFeatureBlock(int blockId)
{
    const NewFeatureDef *def = findDef(blockId);
    return def != nullptr && def->kind <= 3;
}

bool isXrayBlock(int blockId)
{
    if (blockId <= 0 || blockId >= Block::BLOCK_REGISTRY_SIZE)
        return false;
    if (!s_xrayTableBuilt)
        buildXrayTable();
    return s_xrayBlock[blockId];
}

bool isBedBlock(int blockId)
{
    const NewFeatureDef *def = findDef(blockId);
    return def != nullptr && def->kind == 4;
}

bool isSignBlock(int blockId)
{
    const NewFeatureDef *def = findDef(blockId);
    return def != nullptr && (def->kind == 5 || def->kind == 6);
}

bool isStairBlock(int blockId)
{
    const NewFeatureDef *def = findDef(blockId);
    return def != nullptr && def->kind == 7;
}

bool isStairDisplayBlock(int blockId)
{
    for (int i = 0; i < kNewFeatureStairDisplayCount; ++i)
        if (blockId == kNewFeatureStairDisplayIds[i])
            return true;
    return false;
}

const NewFeatureDef *stairDefForDisplay(int displayBlockId, int damage)
{
    if (damage < 0 || damage > 15)
        return nullptr;
    const int displayIndex = displayBlockId - kNewFeatureStairDisplayIds[0];
    if (displayIndex < 0 || displayIndex >= kNewFeatureStairDisplayCount)
        return nullptr;

    static const NewFeatureDef *byDisplay[4][16] = {};
    static bool built = false;
    if (!built)
    {
        for (int i = 0; i < kNewFeatureDefCount; ++i)
        {
            const NewFeatureDef &def = kNewFeatureDefs[i];
            if (def.kind != 7)
                continue;
            const int slot = def.itemId - kNewFeatureStairDisplayIds[0];
            if (slot >= 0 && slot < kNewFeatureStairDisplayCount && def.variant >= 0 && def.variant < 16)
                byDisplay[slot][def.variant] = &def;
        }
        built = true;
    }
    return byDisplay[displayIndex][damage];
}

int stairBlockForDisplay(int displayBlockId, int damage)
{
    const NewFeatureDef *def = stairDefForDisplay(displayBlockId, damage);
    return def != nullptr ? def->id : -1;
}

int stairTextureForDisplay(int displayBlockId, int damage, int side)
{
    const NewFeatureDef *def = stairDefForDisplay(displayBlockId, damage);
    if (def == nullptr)
        return -1;
    if (side == 1 && def->topTile >= 0)
        return def->topTile;
    if (side == 0 && def->bottomTile >= 0)
        return def->bottomTile;
    return def->tile;
}

const char *stairKeyForDisplay(int displayBlockId, int damage)
{
    const NewFeatureDef *def = stairDefForDisplay(displayBlockId, damage);
    return def != nullptr ? def->key : nullptr;
}

bool isBedItem(int itemId)
{
    // ItemStack/itemList IDs are shifted by 256 (Item::shiftedIndex).
    return itemId >= 2256 && itemId <= 2271;
}

bool isSignItem(int itemId)
{
    return itemId >= 2272 && itemId <= 2283;
}

bool isCraftItem(int itemId)
{
    for (int i = 0; i < kNewFeatureCraftItemCount; ++i)
        if (itemId == 256 + kNewFeatureCraftItemDefs[i].id)
            return true;
    return false;
}

bool craftItemIsEquipment(int itemId)
{
    for (int i = 0; i < kNewFeatureCraftItemCount; ++i)
    {
        const NewFeatureCraftItemDef &def = kNewFeatureCraftItemDefs[i];
        if (itemId == 256 + def.id)
            return def.kind >= 1;
    }
    return false;
}

int bedParticleTile(int blockId)
{
    const NewFeatureDef *def = findDef(blockId);
    return def != nullptr && def->kind == 4 ? def->tile : -1;
}

bool isNewFeatureItem(int itemId)
{
    // Block items keep their block id, but only in the legacy 0..255 item
    // namespace. Real stair blocks above 255 are not item ids and must not
    // shadow the vanilla items that share that number.
    return (itemId >= 0 && itemId < 256 && isNewFeatureBlock(itemId)) ||
           (itemId >= kNewFeatureAtlas2FirstId && itemId <= kNewFeatureAtlas2LastId) ||
           isStairDisplayBlock(itemId) || isCraftItem(itemId) ||
           (itemId >= 2256 && itemId <= 2283);
}

const char *translatedName(const std::string &key, bool spanish)
{
    for (int i = 0; i < kNewFeatureDefCount; ++i)
    {
        const NewFeatureDef &def = kNewFeatureDefs[i];
        if (key == def.key)
            return spanish ? def.spanish : def.english;
    }
    for (int i = 0; i < kNewFeatureCraftItemCount; ++i)
    {
        const NewFeatureCraftItemDef &def = kNewFeatureCraftItemDefs[i];
        if (key == def.key)
            return spanish ? def.spanish : def.english;
    }
    return nullptr;
}

bool enabledForWorld(World *world)
{
    if (world == nullptr)
        return false;
    WorldInfo *info = world->getWorldInfo();
    return info != nullptr && info->isNewFeaturesEnabled();
}

bool enabledForCurrentWorld()
{
    Minecraft *mc = Minecraft::getMinecraft();
    return mc != nullptr && enabledForWorld(mc->theWorld);
}
}
