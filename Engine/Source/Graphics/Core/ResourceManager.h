#pragma once
#include <LLGL/LLGL.h>

#include "Model.h"
#include "Texture.h"
#include "Font.h"

using GLuint = unsigned int;

class Animator;
class RenderSystem;

class ResourceManager
{
public:
	ResourceManager(RenderSystem& renderSystem);

	LLGL::Texture& GetTexture(int textureId);
	LLGL::Sampler& GetSampler(int textureId);


	void LoadFont(const char* fontFile);
	const FontData& GetFont() const { return mFont; }
	Model& GetModel(const std::string& modelName);

	static bool CreateSimpleOpenGLTexture(const std::string& filename, GLuint* out_texture, int* out_width,
	                                      int* out_height);

	const std::vector<uint8_t>& GetFontAtlasData() const { return mFontAtlasData; }
	bool IsFontLoaded() const { return mFontLoaded; }

	void Shutdown();

private:
	int _LoadTexture(const tinygltf::Image& image);

	// GLTF Model parsing
	void _LoadModel(const std::string& fullPath, int modelId);

	std::unique_ptr<MeshData> _ProcessMesh(const tinygltf::Model& model, int meshIndex);
	void _ProcessSkin(const tinygltf::Model& model, Model& newModel, int skinIndex) const;
	void _ProcessAnimations(const tinygltf::Model& model, Model& newModel) const;

	RenderSystem& mRenderSystem;

	std::unordered_map<std::string, int> mModelIds;
	std::vector<std::unique_ptr<Model>> mModels;

	std::unordered_map<std::string, int> mTextureIds;
	std::vector<std::unique_ptr<Texture>> mTextures;

	std::vector<uint8_t> mFontAtlasData;

	int mTextureNum = 0;
	FontData mFont;
	bool mFontLoaded = false;
};
