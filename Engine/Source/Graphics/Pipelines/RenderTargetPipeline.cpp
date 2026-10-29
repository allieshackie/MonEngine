#include "RenderTargetPipeline.h"

PostProcessPipeline::PostProcessPipeline(const LLGL::RenderSystemPtr& renderSystem, LLGL::RenderTarget& outputTarget)
{
	// The vertex shader generates a fullscreen triangle from gl_VertexID.
	InitShader(renderSystem, {}, "sobelPP.vert", "sobelPP.frag");

	LLGL::SamplerDescriptor samplerDesc;
	samplerDesc.addressModeU = LLGL::SamplerAddressMode::Clamp;
	samplerDesc.addressModeV = LLGL::SamplerAddressMode::Clamp;
	samplerDesc.mipMapEnabled = false;

	LLGL::PipelineLayoutDescriptor layoutDesc;
	{
		layoutDesc.bindings = {
			LLGL::BindingDescriptor{
				"screenTexture", LLGL::ResourceType::Texture, LLGL::BindFlags::Sampled,
				LLGL::StageFlags::FragmentStage, 0
			}
		};
		layoutDesc.staticSamplers = {
			LLGL::StaticSamplerDescriptor{
				"screenTextureSampler", LLGL::StageFlags::FragmentStage, 0, samplerDesc
			}
		};
	}
	mPipelineLayout = renderSystem->CreatePipelineLayout(layoutDesc);

	LLGL::GraphicsPipelineDescriptor pipelineDesc;
	{
		pipelineDesc.vertexShader = &mShader->GetVertexShader();
		pipelineDesc.fragmentShader = &mShader->GetFragmentShader();
		pipelineDesc.pipelineLayout = mPipelineLayout;
		pipelineDesc.renderPass = outputTarget.GetRenderPass();
		pipelineDesc.primitiveTopology = LLGL::PrimitiveTopology::TriangleList;
		pipelineDesc.depth.testEnabled = false;
		pipelineDesc.depth.writeEnabled = false;
		pipelineDesc.rasterizer.cullMode = LLGL::CullMode::Disabled;
	}
	mPipeline = renderSystem->CreatePipelineState(pipelineDesc);

	LLGL::BufferDescriptor vertexBufferDesc;
	{
		vertexBufferDesc.size = 1;
		vertexBufferDesc.bindFlags = LLGL::BindFlags::VertexBuffer;
	}
	mVertexBuffer = renderSystem->CreateBuffer(vertexBufferDesc);
}

void PostProcessPipeline::Render(LLGL::CommandBuffer& commands, LLGL::Texture& sceneTexture, LLGL::Extent2D outputSize) const
{
	commands.SetPipelineState(*mPipeline);
	commands.SetViewport(outputSize);
	commands.SetVertexBuffer(*mVertexBuffer);
	commands.SetResource(0, sceneTexture);
	commands.Draw(3, 0);
}
