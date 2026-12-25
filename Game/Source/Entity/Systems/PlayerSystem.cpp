#include "LLGL/Key.h"

#include "Core/World.h"
#include "Entity/Entity.h"
#include "Entity/Components/PlayerComponent.h"
#include "Input/InputHandler.h"

#include "PlayerSystem.h"

PlayerSystem::PlayerSystem(std::weak_ptr<InputHandler> inputHandler, EventPublisher& eventPublisher)
	: mInputHandler(inputHandler)
{
	eventPublisher.AddWorldCreatedListener(
		[this](std::weak_ptr<World> world) {
			_ClearInputHandlers();

			if (const auto worldShared = world.lock())
			{
				World* worldPtr = worldShared.get();
				EntityEventFunc func = [this, worldPtr](entt::entity entityId)
				{
					if (Entity* entity = worldPtr->GetEntityForId(entityId))
					{
						SpawnPlayer(entity);
					}
				};
				worldShared->ConnectOnConstruct<PlayerComponent>(func);

				EntityEventFunc removeFunc = [this](entt::entity)
				{
					_ClearInputHandlers();
				};
				worldShared->ConnectOnDestroy<PlayerComponent>(removeFunc);
			}
		}
	);
}

void PlayerSystem::_ClearInputHandlers()
{
	if (const auto inputHandler = mInputHandler.lock())
	{
		for (const auto handler : mHandlers)
		{
			inputHandler->Unregister(handler);
		}
	}
	mHandlers.clear();
}

void PlayerSystem::SpawnPlayer(Entity* entity)
{
	auto& player = entity->GetComponent<PlayerComponent>();

	if (const auto inputHandler = mInputHandler.lock())
	{
		// Forward
		HandlerId wDownHandler = inputHandler->RegisterButtonDownHandler(LLGL::Key::W, [&player]()
		{
			player.mMovementInput |= MovementInput::Forward;
		});

		HandlerId wUpHandler = inputHandler->RegisterButtonUpHandler(LLGL::Key::W, [&player]()
		{
			player.mMovementInput &= ~(MovementInput::Forward);
		});
		

		// Back
		HandlerId sDownHandler = inputHandler->RegisterButtonDownHandler(LLGL::Key::S, [&player]()
		{
			player.mMovementInput |= MovementInput::Backward;
		});

		HandlerId sUpHandler = inputHandler->RegisterButtonUpHandler(LLGL::Key::S, [&player]()
		{
			player.mMovementInput &= ~(MovementInput::Backward);
		});

		// Left
		HandlerId aDownHandler = inputHandler->RegisterButtonDownHandler(LLGL::Key::A, [&player]()
		{
			player.mMovementInput |= MovementInput::Left;
		});

		HandlerId aUpHandler = inputHandler->RegisterButtonUpHandler(LLGL::Key::A, [&player]()
		{
			player.mMovementInput &= ~(MovementInput::Left);
		});

		// Right
		HandlerId dDownHandler = inputHandler->RegisterButtonDownHandler(LLGL::Key::D, [&player]()
		{
			player.mMovementInput |= MovementInput::Right;
		});

		HandlerId dUpHandler = inputHandler->RegisterButtonUpHandler(LLGL::Key::D, [&player]()
		{
			player.mMovementInput &= ~(MovementInput::Right);
		});

		// Jump
		HandlerId jumpDownHandler = inputHandler->RegisterButtonDownHandler(LLGL::Key::Space, [&player]()
		{
			if (!player.mJumpHeld)
			{
				player.mMovementInput |= MovementInput::Jump;
				player.mJumpHeld = true;
			}
		});
		HandlerId jumpUpHandler = inputHandler->RegisterButtonUpHandler(LLGL::Key::Space, [&player]()
		{
			player.mJumpHeld = false;
			player.mJumpReleased = true;
		});

		mHandlers.push_back(wDownHandler);
		mHandlers.push_back(wUpHandler);
		mHandlers.push_back(sDownHandler);
		mHandlers.push_back(sUpHandler);
		mHandlers.push_back(aDownHandler);
		mHandlers.push_back(aUpHandler);
		mHandlers.push_back(dDownHandler);
		mHandlers.push_back(dUpHandler);
		mHandlers.push_back(jumpDownHandler);
		mHandlers.push_back(jumpUpHandler);
	}
}
