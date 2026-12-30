#pragma once

#include "ModelBase.h"
#include "skin/PlayerGenderConfig.h"
#include "skin/BreastPhysicsState.h"

class ModelRenderer;

struct BipedGenderRenderParams
{
	bool active = false;
	bool isArmorLayer = false;
	bool breathing = true;
	bool uniboob = true;
	bool bounceEnabled = false;
	bool isChestplateOccupied = false;
	float breastSize = 0.6f;
	float xOffset = 0.0f;
	float yOffset = 0.0f;
	float zOffset = 0.0f;
	float cleavage = 0.0f;
	float leftSize = 0.6f;
	float leftPosX = 0.0f;
	float leftPosY = 0.0f;
	float leftRotY = 0.0f;
	float rightSize = 0.6f;
	float rightPosX = 0.0f;
	float rightPosY = 0.0f;
	float rightRotY = 0.0f;
};

// net.minecraft.src.ModelBiped
class ModelBiped : public ModelBase
{
public:
	ModelBiped();
	~ModelBiped() override;
	ModelBiped(float f);
	ModelBiped(float f, float f1);

	void render(float f, float f1, float f2, float f3, float f4, float f5) override;
	void setRotationAngles(float f, float f1, float f2, float f3, float f4, float f5) override;
	void renderEars(float f);
	void renderCloak(float f);
	void configureBreastBoxes(bool armorUVs);
	// Switches the player model between the classic 64x32 layout and the
	// modern 64x64 layout (with optional slim 3px arms).
	void setModernSkin(bool modern, bool slim);
	ModelRenderer *getHeadRenderer() const;
	ModelRenderer *getBodyRenderer() const;
	ModelRenderer *getRightArmRenderer() const;
	void setGenderFromConfig(const PlayerGenderConfig *cfg,
	                         const BreastPhysicsState *leftPhys,
	                         const BreastPhysicsState *rightPhys,
	                         float partialTick, bool isArmor, bool chestplateOccupied);
	void clearGenderParams();

private:
	void renderBreasts(float ageInTicks, float scale);
	void syncModernParts();

public:
	ModelRenderer *bipedHead;
	ModelRenderer *bipedHeadwear;
	ModelRenderer *bipedBody;
	ModelRenderer *bipedRightArm;
	ModelRenderer *bipedLeftArm;
	ModelRenderer *bipedRightLeg;
	ModelRenderer *bipedLeftLeg;
	ModelRenderer *bipedEars;
	ModelRenderer *bipedCloak;
	ModelRenderer *bipedBreastLeft;
	ModelRenderer *bipedBreastRight;
	ModelRenderer *bipedBreastLeftModern;
	ModelRenderer *bipedBreastRightModern;

	// Modern 64x64 player layout (all texture height 64). Kept separate from
	// the legacy boxes so mobs/subclasses and armor models keep their 64x32
	// UV mapping untouched.
	bool modernSkin;
	bool slimSkin;
	ModelRenderer *modernHead;
	ModelRenderer *modernHeadwear;
	ModelRenderer *modernBody;
	ModelRenderer *modernBodyOverlay;
	ModelRenderer *modernRightArm;
	ModelRenderer *modernLeftArm;
	ModelRenderer *modernRightArmSlim;
	ModelRenderer *modernLeftArmSlim;
	ModelRenderer *modernRightArmOverlay;
	ModelRenderer *modernLeftArmOverlay;
	ModelRenderer *modernRightArmOverlaySlim;
	ModelRenderer *modernLeftArmOverlaySlim;
	ModelRenderer *modernRightLeg;
	ModelRenderer *modernLeftLeg;
	ModelRenderer *modernRightLegOverlay;
	ModelRenderer *modernLeftLegOverlay;
	BipedGenderRenderParams genderParams;
	int heldItemLeft;
	int heldItemRight;
	bool isSneak;
	bool aimedBow;
};
