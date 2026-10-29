#include "LLGL/Platform/Win32/Win32NativeHandle.h"
#include "LLGL/Utils/TypeNames.h"
#include <glm/ext/matrix_clip_space.hpp>

#include "Input/InputHandler.h"
#include "RenderSystem.h"

#include "WindowContext.h"

WindowContext::WindowContext(RenderSystem& system, const LLGL::Extent2D screenSize, const LLGL::ColorRGBAf backgroundColor,
                             const LLGL::UTF8String& title, bool transparent)
	: mBackgroundColor(backgroundColor), mSystem(system)
{
	const auto display = LLGL::Display::GetPrimary();

	// Create swap-chain
	LLGL::SwapChainDescriptor swapChainDesc;
	{
		swapChainDesc.resolution = display != nullptr
			? _ScaleResolution(screenSize, display->GetScale())
			: screenSize;
		swapChainDesc.samples = mSamplesCount;
	}
	mSwapChain = system.GetSystem()->CreateSwapChain(swapChainDesc);

	mSwapChain->SetVsyncInterval(1);
	mSwapChain->SetName("SwapChain");

	// Print renderer information
	const auto& info = system.GetSystem()->GetRendererInfo();
	const auto swapChainRes = mSwapChain->GetResolution();

	std::cout << "render system:" << std::endl;
	std::cout << "  renderer:           " << info.rendererName << std::endl;
	std::cout << "  device:             " << info.deviceName << std::endl;
	std::cout << "  vendor:             " << info.vendorName << std::endl;
	std::cout << "  shading language:   " << info.shadingLanguageName << std::endl;
	std::cout << std::endl;
	std::cout << "swap-chain:" << std::endl;
	std::cout << "  resolution:         " << swapChainRes.width << " x " << swapChainRes.height << std::endl;
	std::cout << "  samples:            " << mSwapChain->GetSamples() << std::endl;
	std::cout << "  colorFormat:        " << LLGL::ToString(mSwapChain->GetColorFormat()) << std::endl;
	std::cout << "  depthStencilFormat: " << LLGL::ToString(mSwapChain->GetDepthStencilFormat()) << std::endl;
	std::cout << std::endl;

	// NOTE: Projection update must occur after debug shader is initialized
	UpdateProjection();
	_CreateWindow(title, transparent);
}

bool WindowContext::GetSurfaceNativeHandle(void* nativeHandle, std::size_t nativeHandleSize) const
{
	return mSwapChain->GetSurface().GetNativeHandle(nativeHandle, nativeHandleSize);
}

LLGL::Extent2D WindowContext::GetResolution() const
{
	return mSwapChain->GetResolution();
}

void WindowContext::AddEventListener(const std::shared_ptr<LLGL::Window::EventListener>& eventListener)
{
	auto& window = LLGL::CastTo<LLGL::Window>(mSwapChain->GetSurface());
	window.AddEventListener(eventListener);
}

void WindowContext::SetBackgroundClearColor(const LLGL::ColorRGBAf color)
{
	mBackgroundColor = color;
}

void WindowContext::Render(std::weak_ptr<World> world)
{
	LLGL::CommandBuffer& commands = mSystem.GetCommands(); 
	LLGL::CommandQueue& queue = mSystem.GetCommandQueue();

	// Render Commands to Queue
	commands.Begin();

	// Initial pass into the render target
	commands.BeginRenderPass(mSystem.GetRenderTarget());
	commands.Clear(LLGL::ClearFlags::ColorDepth, { mBackgroundColor.r, mBackgroundColor.g, mBackgroundColor.b, mBackgroundColor.a});
	commands.SetViewport(mSystem.GetRenderTarget().GetResolution());
	mSystem.Render(world);
	commands.EndRenderPass();

	commands.BeginRenderPass(*mSwapChain);
	commands.Clear(LLGL::ClearFlags::ColorDepth, { mBackgroundColor.r, mBackgroundColor.g, mBackgroundColor.b, mBackgroundColor.a});
	mSystem.RenderPostProcess(mSwapChain->GetResolution());
	commands.EndRenderPass();

	commands.End();
	queue.Submit(commands);

	// The OpenGL GUI is drawn after this command buffer is submitted.
}

void WindowContext::Present()
{
	mSwapChain->Present();
}

bool WindowContext::ProcessEvents() const
{
	const LLGL::Window& window = LLGL::CastTo<LLGL::Window>(mSwapChain->GetSurface());
	return mSwapChain->GetSurface().ProcessEvents() && !window.HasQuit();
}

void WindowContext::UpdateProjection()
{
	mSystem.UpdateProjections(mSwapChain->GetResolution());
}

glm::vec3 WindowContext::NormalizedDeviceCoords(glm::vec3 vec) const
{
	const auto res = mSwapChain->GetResolution();
	return {
		(2.0f * vec.x) / res.width - 1.0f,
		1.0f - (2.0f * vec.y) / res.height,
		vec.z
	};
}

void WindowContext::ResizeBuffers(const LLGL::Extent2D& size)
{
	mSwapChain->ResizeBuffers(size);
	mSystem.ResizeRenderTarget(mSwapChain->GetResolution());
	mViewportSizeChanged = true;
}

void WindowContext::_CreateWindow(const LLGL::UTF8String& title,bool transparent)
{
	// get window from context surface
	auto& window = LLGL::CastTo<LLGL::Window>(mSwapChain->GetSurface());

	// Needs L outside of quotes?
	window.SetTitle(title);

	// Change window descriptor to allow resizing
	auto wndDesc = window.GetDesc();
	wndDesc.flags |= LLGL::WindowFlags::Visible | LLGL::WindowFlags::Resizable;
	if (transparent)
	{
		wndDesc.flags &= ~LLGL::WindowFlags::Borderless;
		wndDesc.flags &= ~LLGL::WindowFlags::Resizable;
	}
	window.SetDesc(wndDesc);

	// Add window resize listener
	window.AddEventListener(std::make_shared<ResizeEventHandler>(*this));
	if (transparent)
	{
		LLGL::NativeHandle mainWindowHandle;
		GetSurfaceNativeHandle(&mainWindowHandle, sizeof(mainWindowHandle));

		SetWindowLong(mainWindowHandle.window, GWL_EXSTYLE,
		              GetWindowLong(mainWindowHandle.window, GWL_EXSTYLE) | WS_EX_LAYERED);
		SetWindowPos(mainWindowHandle.window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

		SetLayeredWindowAttributes(mainWindowHandle.window, RGB(255, 0, 255), 0, LWA_COLORKEY);
	}

	window.Show();
}

LLGL::Extent2D WindowContext::_ScaleResolution(const LLGL::Extent2D& res, float scale)
{
	const float wScaled = static_cast<float>(res.width) * scale;
	const float hScaled = static_cast<float>(res.height) * scale;
	return LLGL::Extent2D
	{
		static_cast<std::uint32_t>(wScaled + 0.5f),
		static_cast<std::uint32_t>(hScaled + 0.5f)
	};
}
