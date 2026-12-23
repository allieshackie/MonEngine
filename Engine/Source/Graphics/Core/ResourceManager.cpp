#include <glad/glad.h>
#include <glm/gtc/type_ptr.hpp>
#include <filesystem>
#include <stb_image.h>
#include <imgui.h>

#include "Graphics/RenderSystem.h"
#include "Graphics/Core/Node.h"
#include "Util/gltfHelpers.h"
#include "Util/FileSystem.h"

#include "ResourceManager.h"

// Must be included here to define macros properly
#define STB_TRUETYPE_IMPLEMENTATION
#include "Graphics/Util/stb_truetype.h"

ResourceManager::ResourceManager(RenderSystem& renderSystem) : mRenderSystem(renderSystem) 
{
}

LLGL::Texture& ResourceManager::GetTexture(int textureId)
{
	if (mTextures.empty())
	{
		MON_ASSERT(!mTextures.empty(), "Textures empty");
	}
	if (textureId < 0 || static_cast<size_t>(textureId) >= mTextures.size())
	{
		return mTextures[0]->GetTextureData();
	}
	return mTextures[textureId]->GetTextureData();
}

LLGL::Sampler& ResourceManager::GetSampler(int textureId)
{
	if (mTextures.empty())
	{
		MON_ASSERT(!mTextures.empty(), "Textures empty");
	}
	if (textureId < 0 || static_cast<size_t>(textureId) >= mTextures.size())
	{
		return mTextures[0]->GetSamplerData();
	}
	return mTextures[textureId]->GetSamplerData();
}

// Simple helper function to load an image into a OpenGL texture with common settings
bool ResourceManager::CreateSimpleOpenGLTexture(const std::string& filename, GLuint* out_texture, int* out_width,
                                                int* out_height)
{
	// Load from file
	int image_width, image_height = 0;
	const std::string fullPath = ASSETS_FOLDER + filename;
	unsigned char* image_data = stbi_load(fullPath.c_str(), &image_width, &image_height, nullptr, 4);
	if (image_data == nullptr)
	{
		return false;
	}

	// Create a OpenGL texture identifier
	GLuint image_texture;
	glGenTextures(1, &image_texture);
	glBindTexture(GL_TEXTURE_2D, image_texture);

	// Setup filtering parameters for display
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	// This is required on WebGL for non power-of-two textures
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); // Same

	// Upload pixels into texture
#if defined(GL_UNPACK_ROW_LENGTH) && !defined(__EMSCRIPTEN__)
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
#endif
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, image_width, image_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image_data);
	stbi_image_free(image_data);

	*out_texture = image_texture;
	*out_width = image_width;
	*out_height = image_height;

	return true;
}

void ResourceManager::Shutdown()
{
	mModels.clear();
	mModelIds.clear();

	mTextures.clear();
	mTextureIds.clear();
	mTextureNum = 0;
}

int ResourceManager::_LoadTexture(const tinygltf::Image& image)
{
	mTextures.push_back(std::make_unique<Texture>(mRenderSystem.GetSystem(), image));
	mTextureIds[image.name] = mTextureNum++;
	return mTextureIds[image.name];
}

void ResourceManager::_LoadModel(const std::string& fullPath, int modelId)
{
	tinygltf::TinyGLTF gltf_ctx;
	std::string err;
	std::string warn;

	tinygltf::Model model;

	bool result = gltf_ctx.LoadASCIIFromFile(&model, &err, &warn, fullPath);

	if (!warn.empty())
	{
		printf("Warn: %s\n", warn.c_str());
	}

	if (!err.empty())
	{
		printf("Err: %s\n", err.c_str());
	}

	if (!result)
	{
		printf("Failed to parse glTF\n");
	}

	auto newModel = std::make_unique<Model>(modelId, model.nodes.size());
	int meshIndex = 0;

	for (int i = 0; i < model.nodes.size(); i++)
	{
		const auto node = model.nodes[i];

		const auto newNode = newModel->GetNodeAt(i);
		newNode->mTransform = gltfHelpers::GetNodeTransform(node);
		newNode->mName = node.name;

		if (node.mesh != -1)
		{
			newModel->AddMesh(_ProcessMesh(model, node.mesh));
			newNode->mMeshIndex = meshIndex++;
		}

		if (node.skin != -1)
		{
			_ProcessSkin(model, *newModel, node.skin);
		}

		newNode->mChildren = node.children;
	}

	_ProcessAnimations(model, *newModel);
	newModel->SetRootSceneIndex(model.scenes[0].nodes[0]);
	glm::vec3 globalMin = glm::vec3(FLT_MAX);
	glm::vec3 globalMax = glm::vec3(-FLT_MAX);

	for (const auto& mesh : newModel->GetMeshes())
	{
		globalMin = glm::min(globalMin, mesh->mMinBounds);
		globalMax = glm::max(globalMax, mesh->mMaxBounds);
	}

	newModel->SetMinBounds(globalMin);
	newModel->SetMaxBounds(globalMax);

	newModel->InitializeBuffers(mRenderSystem);

	mModels.push_back(std::move(newModel));
}

std::unique_ptr<MeshData> ResourceManager::_ProcessMesh(const tinygltf::Model& model, int meshIndex)
{
	const auto& mesh = model.meshes[meshIndex];

	auto meshData = std::make_unique<MeshData>();
	meshData->mName = mesh.name;

	for (const auto& primitive : mesh.primitives)
	{
		const float* positions = nullptr;
		int posCount = 0;
		if (const auto& it = primitive.attributes.find("POSITION"); it != primitive.attributes.end())
		{
			positions = gltfHelpers::GetgltfBuffer<const float*>(model, it->second, posCount);
		}

		// Retrieve normals (if they exist)
		const float* normals = nullptr;
		if (const auto& it = primitive.attributes.find("NORMAL"); it != primitive.attributes.end())
		{
			normals = gltfHelpers::GetgltfBuffer<const float*>(model, it->second);
		}

		// Retrieve texture coordinates (if they exist)
		const float* texCoords = nullptr;
		if (const auto& it = primitive.attributes.find("TEXCOORD_0"); it != primitive.attributes.end())
		{
			texCoords = gltfHelpers::GetgltfBuffer<const float*>(model, it->second);
		}

		// Retrieve bone IDs (JOINTS_0)
		const unsigned char* joints = nullptr;
		if (const auto& it = primitive.attributes.find("JOINTS_0"); it != primitive.attributes.end())
		{
			joints = gltfHelpers::GetgltfBuffer<const unsigned char*>(model, it->second);
		}

		// Retrieve bone weights (WEIGHTS_0)
		const float* weights = nullptr;
		if (const auto& it = primitive.attributes.find("WEIGHTS_0"); it != primitive.attributes.end())
		{
			weights = gltfHelpers::GetgltfBuffer<const float*>(model, it->second);
		}

		glm::vec3 minBounds(std::numeric_limits<float>::max());
		glm::vec3 maxBounds(std::numeric_limits<float>::lowest());

		meshData->mVertices.resize(posCount);
		for (int vertId = 0; vertId < posCount; vertId++)
		{
			// Position
			meshData->mVertices[vertId].position = glm::make_vec3(&positions[vertId * VEC3_STEP]);

			minBounds = glm::min(minBounds, meshData->mVertices[vertId].position);
			maxBounds = glm::max(maxBounds, meshData->mVertices[vertId].position);

			// Normal (optional)
			if (normals)
			{
				meshData->mVertices[vertId].normal = glm::make_vec3(&normals[vertId * VEC3_STEP]);
			}
			else
			{
				meshData->mVertices[vertId].normal = glm::vec3(0.0f, 0.0f, 0.0f); // Default if no normal provided
			}

			// Texture coordinates (optional)
			if (texCoords)
			{
				meshData->mVertices[vertId].texCoord = glm::make_vec2(&texCoords[vertId * VEC2_STEP]);
				meshData->mVertices[vertId].texCoord.y = 1.0f - meshData->mVertices[vertId].texCoord.y;
			}
			else
			{
				meshData->mVertices[vertId].texCoord = glm::vec2(0.0f, 0.0f); // Default if no tex coords provided
			}

			// Bone IDs (optional)
			if (joints)
			{
				auto jointVec = glm::make_vec4(&joints[vertId * VEC4_STEP]);
				meshData->mVertices[vertId].boneIds[0] = model.skins[0].joints[jointVec[0]];
				meshData->mVertices[vertId].boneIds[1] = model.skins[0].joints[jointVec[1]];
				meshData->mVertices[vertId].boneIds[2] = model.skins[0].joints[jointVec[2]];
				meshData->mVertices[vertId].boneIds[3] = model.skins[0].joints[jointVec[3]];
			}
			else
			{
				// Default to no bone influence
				for (int j = 0; j < 4; ++j)
				{
					meshData->mVertices[vertId].boneIds[j] = -1;
				}
			}

			// Weights (optional)
			if (weights)
			{
				auto weightVec = glm::make_vec4(&weights[vertId * VEC4_STEP]);
				meshData->mVertices[vertId].weights[0] = weightVec[0];
				meshData->mVertices[vertId].weights[1] = weightVec[1];
				meshData->mVertices[vertId].weights[2] = weightVec[2];
				meshData->mVertices[vertId].weights[3] = weightVec[3];
			}
			else
			{
				// Default to no bone weight
				for (int j = 0; j < 4; ++j)
				{
					meshData->mVertices[vertId].weights[j] = 0.0f;
				}
			}
		}

		meshData->mMinBounds = minBounds;
		meshData->mMaxBounds = maxBounds;

		// Indices
		if (primitive.indices != -1)
		{
			int indicesCount = 0;
			const auto indices = gltfHelpers::GetgltfBuffer<const unsigned short
				*>(model, primitive.indices, indicesCount);

			meshData->mIndices.resize(indicesCount);
			for (int index = 0; index < indicesCount; ++index)
			{
				meshData->mIndices[index] = indices[index];
			}
		}

		// Handle textures
		int materialIndex = primitive.material;
		if (materialIndex >= 0 && materialIndex < model.materials.size())
		{
			const auto& material = model.materials[materialIndex];
			const auto& pbr = material.pbrMetallicRoughness;

			int texIndex = pbr.baseColorTexture.index;
			if (texIndex >= 0 && texIndex < model.textures.size())
			{
				const auto& texture = model.textures[texIndex];
				int imageIndex = texture.source;

				if (imageIndex >= 0 && imageIndex < model.images.size())
				{
					const auto& image = model.images[imageIndex];
					meshData->mTextureId = _LoadTexture(image);
				}
			}
		}
	}

	return meshData;
}

void ResourceManager::_ProcessSkin(const tinygltf::Model& model, Model& newModel, int skinIndex) const
{
	const auto& skin = model.skins[skinIndex];
	// Get a pointer to the raw matrix data
	int matrixByteOffset = 0;
	const auto matrixData = gltfHelpers::GetgltfBuffer<const float*>(
		model, skin.inverseBindMatrices, matrixByteOffset);

	newModel.SetRootJointIndex(skin.joints[0]);

	// Loop over each bone node (joint) in the skin
	for (size_t i = 0; i < skin.joints.size(); ++i)
	{
		int nodeIndex = skin.joints[i];
		const tinygltf::Node& node = model.nodes[nodeIndex];

		auto joint = std::make_unique<JointData>();
		joint->mId = node.name;
		//joint->mLocalTransform = gltfHelpers::GetNodeTransform(node);
		joint->mInverseBindMatrix = glm::make_mat4(&matrixData[i * 16]);

		newModel.AddBoneNameToIndex(node.name, nodeIndex);

		// Store the bone info in the map (using node index as the key)
		newModel.AddJointData(nodeIndex, std::move(joint));

		auto newNode = newModel.GetNodeAt(nodeIndex);
		newNode->mJointIndex = nodeIndex;
	}
}

void ResourceManager::_ProcessAnimations(const tinygltf::Model& model, Model& newModel) const
{
	for (const auto& animation : model.animations)
	{
		auto modelAnim = std::make_unique<Animation>();
		modelAnim->mName = animation.name;
		for (const auto& channel : animation.channels)
		{
			const auto& sampler = animation.samplers[channel.sampler];

			bool newNode = false;

			AnimNode* animNode = nullptr;
			for (auto& node : modelAnim->mAnimNodes)
			{
				if (node->mNodeIndex == channel.target_node)
				{
					animNode = node.get();
					break;
				}
			}

			if (animNode == nullptr)
			{
				animNode = new AnimNode();
				animNode->mNodeIndex = channel.target_node;
				newNode = true;
			}

			// Get keyframe times (timestamps)
			int keyframeCount = 0;
			const auto keyframeTimes = gltfHelpers::GetgltfBuffer<const float*>(model, sampler.input, keyframeCount);

			if (channel.target_path == "translation")
			{
				const auto positions = gltfHelpers::GetgltfBuffer<const float*>(model, sampler.output);

				for (int i = 0; i < keyframeCount; ++i)
				{
					KeyframeVec keyframe;
					keyframe.mData = {
						positions[VEC3_STEP * i], positions[VEC3_STEP * i + 1], positions[VEC3_STEP * i + 2]
					};
					keyframe.mTimeStamp = keyframeTimes[i];
					animNode->mPositions.push_back(keyframe);
				}
			}
			else if (channel.target_path == "rotation")
			{
				const auto rotations = gltfHelpers::GetgltfBuffer<const float*>(model, sampler.output);

				for (int i = 0; i < keyframeCount; ++i)
				{
					KeyframeQuat keyframe;
					keyframe.mData = {
						glm::normalize(glm::quat(
							rotations[VEC4_STEP * i + 3], rotations[VEC4_STEP * i], rotations[VEC4_STEP * i + 1],
							rotations[VEC4_STEP * i + 2]))
					};
					keyframe.mTimeStamp = keyframeTimes[i];
					animNode->mRotations.push_back(keyframe);
				}
			}
			else if (channel.target_path == "scale")
			{
				const auto scales = gltfHelpers::GetgltfBuffer<const float*>(model, sampler.output);

				for (int i = 0; i < keyframeCount; ++i)
				{
					KeyframeVec keyframe;
					keyframe.mData = {scales[VEC3_STEP * i], scales[VEC3_STEP * i + 1], scales[VEC3_STEP * i + 2]};
					keyframe.mTimeStamp = keyframeTimes[i];
					animNode->mScales.push_back(keyframe);
				}
			}

			// Update the animation's start and end frame times
			modelAnim->mStartFrameTime = keyframeTimes[0];
			for (int i = 0; i < keyframeCount; ++i)
			{
				modelAnim->mStartFrameTime = std::min(modelAnim->mStartFrameTime, keyframeTimes[i]);
				modelAnim->mEndFrameTime = std::max(modelAnim->mEndFrameTime, keyframeTimes[i]);
			}

			if (newNode)
			{
				modelAnim->mAnimNodes.push_back(std::unique_ptr<AnimNode>(animNode));
				animNode = nullptr;
			}
		}

		if (modelAnim->mAnimNodes.size() > 1)
		{
			newModel.AddAnimation(std::move(modelAnim));
		}
	}
}

void ResourceManager::LoadFont(const char* fontFile)
{
	const std::string fontPath = "Fonts/";
	std::string fullPath = ASSETS_FOLDER + fontPath;
	fullPath.append(fontFile);

	ImGuiIO& io = ImGui::GetIO();
	io.Fonts->AddFontFromFileTTF(fullPath.c_str(), mFont.mSize);

	auto fontData = FileSystem::ReadBytes(fullPath);
	if (fontData.empty())
	{
		LLGL::Log::Errorf("Failed to read font: %s\n", fullPath.c_str());
		return;
	}

	mFontAtlasData = std::vector<uint8_t>(mFont.mAtlasWidth * mFont.mAtlasHeight);

	mFont.mCharInfo = std::make_unique<stbtt_packedchar[]>(mFont.mCharCount);

	stbtt_pack_context context;
	if (!stbtt_PackBegin(&context, mFontAtlasData.data(), mFont.mAtlasWidth, mFont.mAtlasHeight, 0, 1, nullptr))
	{
		// Failed to initialize font
		assert(false);
		return;
	}

	stbtt_PackSetOversampling(&context, mFont.mFontOverSampleX, mFont.mFontOverSampleY);
	if (!stbtt_PackFontRange(&context, fontData.data(), 0, mFont.mSize, mFont.mFirstChar, mFont.mCharCount, mFont.mCharInfo.get()))
	{
		// Failed to pack font
		assert(false);
		return;
	}

	stbtt_PackEnd(&context);

	mFontLoaded = true;
}

Model& ResourceManager::GetModel(const std::string& modelName)
{
	const auto it = mModelIds.find(modelName);
	if (it != mModelIds.end())
	{
		return *mModels[it->second];
	}

	// If we can't find model in existing list, then load
	std::string modelPath = "Objects/";
	std::string path = ASSETS_FOLDER + modelPath + modelName;
	size_t modelIndex = mModelIds.size();
	if (path.find(".gltf") != std::string::npos)
	{
		_LoadModel(path, modelIndex);

		const size_t pos = path.find(path);

		// Check if the substring was found
		if (pos != std::string::npos)
		{
			// Erase the substring from the original string
			path.erase(pos, std::strlen(path.c_str()));
		}
		mModelIds[modelName] = modelIndex;
	}

	return *mModels[modelIndex];
}