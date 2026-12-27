#pragma once
#include <glm/gtc/quaternion.hpp>
#include "LLGL/Types.h"

class Camera;
class InputHandler;
class Entity;
class RenderSystem;
class World;

class EntityMenu
{
public:
	EntityMenu(std::weak_ptr<InputHandler> inputHandler, std::weak_ptr<World> world, RenderSystem& renderSystem);
	~EntityMenu();

	void Render(RenderSystem& renderSystem);

	void OnEntityAdded(Entity* entity);
	void OnEntityRemoved(Entity* entity);
	void RenderSelectedEntityMenu(RenderSystem& renderSystem);
	void RenderEntitySelection();

	void QueueClick();

	entt::entity GetSelectedEntity() const { return mSelectedEntity; }

private:
	void _HandleMouseMove(LLGL::Offset2D mousePos);
	glm::vec3 _CalculateMouseRay(glm::vec2 mousePos, const RenderSystem& renderSystem, const Camera& camera) const;
	void _OnClick(const RenderSystem& renderSystem, const Camera& camera);

	glm::vec2 mMousePos = {0, 0};

	// Entity Selection
	entt::entity mSelectedEntity = entt::null;
	std::vector<entt::entity> mEntityList;
	std::vector<const char*> items;

	entt::entity mRotationEntity = entt::null;
	glm::vec3 mRotationDegrees{0.0f};
	glm::quat mDisplayedRotation{1.0f, 0.0f, 0.0f, 0.0f};

	bool mQueuedClick = false;

	std::weak_ptr<World> mWorld;
	std::weak_ptr<InputHandler> mInputHandler;
	std::vector<size_t> mInputHandlers;
	RenderSystem& mRenderSystem;
};
