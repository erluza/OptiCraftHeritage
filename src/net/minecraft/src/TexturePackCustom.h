#pragma once

#include "TexturePackBase.h"
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>

class BufferedImage;
class Minecraft;

// net.minecraft.src.TexturePackCustom
class TexturePackCustom : public TexturePackBase
{
public:
	TexturePackCustom(const std::string &file);
	~TexturePackCustom() override;

	void getTexturePackFolder(Minecraft *minecraft) override;
	void getResourceAsStream(Minecraft *minecraft) override;
	void bindThumbnailTexture(Minecraft *minecraft) override;
	void loadTexturePack() override;
	void closeTexturePackFile() override;
	std::istream* getResourceAsStream(const std::string &s) override;
	std::vector<std::string> listResources(const std::string &prefix, const std::string &suffix) override;
	bool isDefault() const override { return false; }
	std::string getFilePath() const override { return texturePackFile; }

private:
	std::string truncateString(const std::string &s);
	void buildIndex();

	void *texturePackZipFile; // unzFile handle
	int_t texturePackName; // Renderer texture handle
	std::unique_ptr<BufferedImage> texturePackThumbnail;
	std::string texturePackFile;

	struct FilePosData {
		unsigned long long pos_in_zip_directory = 0;
		unsigned long long num_of_file = 0;
	};
	std::unordered_map<std::string, FilePosData> entryIndex;
	std::vector<std::string> allEntryNames;
};
