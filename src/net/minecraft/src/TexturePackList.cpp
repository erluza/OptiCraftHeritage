#include "platform/Log.h"
#include "TexturePackList.h"
#include "platform/Storage.h"
#include "mods/OchPackReader.h"

#include <algorithm>
#include <cctype>
#include <iostream>
#include "TexturePackDefault.h"
#include "TexturePackCustom.h"
#include "Minecraft.h"
#include "GameSettings.h"
#include "java/String.h"

TexturePackList::TexturePackList(Minecraft *minecraft, const std::string &file) :
	mc(minecraft),
	defaultTexturePack(new TexturePackDefault()),
	selectedTexturePack(nullptr)
{
	texturePackDir = file + "/texturepacks";
	PlatformStorage::mkdirs(texturePackDir);
	currentTexturePack = minecraft->gameSettings->skin;
	updateAvailableTexturePacks();
	selectedTexturePack->loadTexturePack();
}

TexturePackList::~TexturePackList()
{
	if (selectedTexturePack != nullptr)
		selectedTexturePack->closeTexturePackFile();
	for (auto &entry : soundPool)
		delete entry.second;
	soundPool.clear();
	availableTexturePacks.clear();
	delete defaultTexturePack;
	defaultTexturePack = nullptr;
	selectedTexturePack = nullptr;
}

bool TexturePackList::setTexturePack(TexturePackBase *texturepackbase)
{
	if (texturepackbase == nullptr)
		texturepackbase = defaultTexturePack;

	if (texturepackbase == selectedTexturePack)
	{
		selectedTexturePack->loadTexturePack();
		return false;
	}
	else
	{
		if (selectedTexturePack != nullptr)
			selectedTexturePack->closeTexturePackFile();
		currentTexturePack = texturepackbase->texturePackFileName;
		selectedTexturePack = texturepackbase;
		mc->gameSettings->skin = currentTexturePack;
		mc->gameSettings->saveOptions();
		selectedTexturePack->loadTexturePack();
		return true;
	}
}

void TexturePackList::updateAvailableTexturePacks()
{
	std::vector<TexturePackBase*> arraylist;
	selectedTexturePack = nullptr;
	arraylist.push_back(defaultTexturePack);

	std::vector<std::string> scanDirs;
	scanDirs.push_back(texturePackDir);
#ifdef PS2_PLATFORM
	scanDirs.push_back("mass:/OptiCraftHeritage/texturepacks");
	scanDirs.push_back("mass:/texturepacks");
	scanDirs.push_back("mass0:/OptiCraftHeritage/texturepacks");
	scanDirs.push_back("mass0:/texturepacks");
#endif

	for (const auto &dir : scanDirs)
	{
		std::vector<std::string> entries;
		if (!PlatformStorage::listPathEntries(dir, entries) || entries.empty())
			continue;

		for (const auto &filename : entries)
		{
			std::string lowerName = filename;
			std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), ::tolower);
			bool isZip = (lowerName.size() >= 4 && lowerName.substr(lowerName.size() - 4) == ".zip");
			bool isOch = (lowerName.size() >= 8 && lowerName.substr(lowerName.size() - 8) == ".ochpack");
			if (!isZip && !isOch)
				continue;

			std::string fullPath = PlatformStorage::join(dir, filename);

			if (isOch)
			{
				OchPackInfo info;
				if (OchPackReader::readInfo(fullPath, info))
				{
					if (info.type == "mod")
					{
						// Skip gameplay code mods
						continue;
					}
				}
			}

			bool alreadyAdded = false;
			for (auto *existing : arraylist)
			{
				if (existing && (existing->texturePackFileName == jstring(filename) || existing->texturePackFileName == jstring(fullPath)))
				{
					alreadyAdded = true;
					break;
				}
			}
			if (alreadyAdded)
				continue;

			std::int64_t fsize = PlatformStorage::getFileSize(fullPath);
			std::string s = filename + ":" + std::to_string(fsize);

			try
			{
				auto it = soundPool.find(s);
				if (it == soundPool.end())
				{
					TexturePackCustom *texturepackcustom = new TexturePackCustom(fullPath);
					texturepackcustom->texturePackFolder = s;
					soundPool[s] = texturepackcustom;
					texturepackcustom->getTexturePackFolder(mc);
				}
				TexturePackBase *texturepackbase1 = soundPool[s];
				if (texturepackbase1->texturePackFileName == currentTexturePack || jstring(fullPath) == currentTexturePack)
				{
					selectedTexturePack = texturepackbase1;
				}
				arraylist.push_back(texturepackbase1);
			}
			catch (std::exception &ioexception)
			{
				MC_LOG_ERROR("game", "%s\n", ioexception.what());
			}
		}
	}

	if (selectedTexturePack == nullptr)
	{
		selectedTexturePack = defaultTexturePack;
	}

	for (auto *tp : availableTexturePacks)
	{
		bool found = false;
		for (auto *tp2 : arraylist)
		{
			if (tp == tp2) { found = true; break; }
		}
		if (!found)
		{
			soundPool.erase(tp->texturePackFolder);
			delete tp;
		}
	}

	availableTexturePacks = arraylist;
}

const std::vector<TexturePackBase*> &TexturePackList::getAvailableTexturePacks() const
{
	return availableTexturePacks;
}

TexturePackBase *TexturePackList::getSelectedTexturePack() const
{
	return selectedTexturePack;
}

bool TexturePackList::deleteTexturePack(TexturePackBase *pack)
{
	if (pack == nullptr || pack == defaultTexturePack)
		return false;

	if (pack == selectedTexturePack)
	{
		setTexturePack(defaultTexturePack);
	}

	std::string path = pack->getFilePath();
	pack->closeTexturePackFile();

	if (!path.empty())
	{
		PlatformStorage::removeFile(path);
		std::remove(path.c_str());
	}

	updateAvailableTexturePacks();
	return true;
}
