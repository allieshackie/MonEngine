#pragma once
#include "PipelineBase.h"

class PostProcessPipeline : public PipelineBase
{
public:
	PostProcessPipeline(const LLGL::RenderSystemPtr& renderSystem, LLGL::RenderTarget& outputTarget);

	void Render(LLGL::CommandBuffer& commands, LLGL::Texture& sceneTexture, LLGL::Extent2D outputSize) const;

private:
	LLGL::Buffer* mVertexBuffer = nullptr;
};
