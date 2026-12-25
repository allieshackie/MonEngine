#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

#include "Core/Camera.h"
#include "Core/World.h"
#include "Entity/Components/AnimationComponent.h"
#include "Entity/Components/CollisionComponent.h"
#include "Entity/Components/PhysicsComponent.h"
#include "Entity/Components/PlayerComponent.h"
#include "Entity/Components/TransformComponent.h"
#include "Physics/PhysicsSystem.h"

#include "MovementSystem.h"

glm::vec3 rotateAxis(0.0f, 1.0f, 0.0f);
float speed = 5.0f;

namespace
{
	constexpr btScalar kJumpSpeed = 12.5f;
	constexpr btScalar kJumpReleaseSpeed = 4.5f;
	constexpr btScalar kRiseGravity = 20.0f;
	constexpr btScalar kFallGravity = 40.0f;
	constexpr btScalar kMinGroundNormalY = 0.5f;
}

static bool _HasGroundContact(const btRigidBody& body, const PhysicsSystem& physicsSystem)
{
	const auto normals = physicsSystem.GetContactNormals(body);
	for (const auto& normal : normals)
	{
		if (normal.y() >= kMinGroundNormalY)
		{
			return true;
		}
	}

	return false;
}

static btVector3 _ClipWallMovement(btVector3 movement, const std::vector<btVector3>& normals)
{
	for (const auto& normal : normals)
	{
		if (btFabs(normal.y()) >= kMinGroundNormalY)
		{
			continue;
		}

		// Pushing into a wall every frame lets contact friction cancel gravity.
		const btVector3 wallNormal(normal.x(), 0, normal.z());
		const btScalar intoWall = movement.dot(wallNormal);
		if (intoWall < 0.0f)
		{
			movement -= wallNormal * (intoWall / wallNormal.length2());
		}
	}

	return movement;
}

MovementSystem::MovementSystem(PhysicsSystem& physicsSystem, EventPublisher& eventPublisher)
	: mPhysicsSystem(physicsSystem)
{
	eventPublisher.AddWorldCreatedListener(
		[this](std::weak_ptr<World> world) {
			mWorld = world;
		}
	);
}

void MovementSystem::FixedUpdate(float)
{
	if (const auto world = mWorld.lock())
	{
		const auto playerView = world->GetRegistry().view<PlayerComponent, PhysicsComponent, CollisionComponent>();
		playerView.each([this](entt::entity entityId, auto& player, const auto&, const auto&)
		{
			auto* body = mPhysicsSystem.GetRigidbody(entityId);
			if (!body || body->isStaticOrKinematicObject())
			{
				return;
			}

			btVector3 velocity = body->getLinearVelocity();
			const bool jumpPressed = (player.mMovementInput & MovementInput::Jump) != 0;
			player.mMovementInput &= ~MovementInput::Jump;

			if (jumpPressed && !player.mJumpRising && _HasGroundContact(*body, mPhysicsSystem))
			{
				velocity.setY(kJumpSpeed);
				body->activate(true);
				body->setLinearVelocity(velocity);
				player.mJumpRising = true;
			}

			if (player.mJumpRising && player.mJumpReleased && velocity.y() > kJumpReleaseSpeed)
			{
				velocity.setY(kJumpReleaseSpeed);
				body->setLinearVelocity(velocity);
			}
			player.mJumpReleased = false;
			player.mJumpRising = player.mJumpRising && velocity.y() > 0.0f;

			const btScalar gravity = velocity.y() > 0.0f ? kRiseGravity : kFallGravity;
			body->setGravity(btVector3(0, -gravity, 0));
		});
	}
}

void MovementSystem::Update(float dt)
{
	if (const auto world = mWorld.lock())
	{
		const auto playerView = world->GetRegistry().view<
			PlayerComponent, AnimationComponent, PhysicsComponent, CollisionComponent, TransformComponent>();
		playerView.each(
			[=](entt::entity entityId, auto& player, auto& anim, auto& physics, const auto& collider, auto& transform)
			{
				_ApplyVelocityFromDirection(player, physics, world->GetCamera());
				_ApplyMovementForce(entityId, mPhysicsSystem, physics, transform);
				_UpdateMovementAnim(anim, physics);

				transform.mRotation = glm::slerp(transform.mRotation, transform.mQueuedRotation, 10.0f * dt);
			});
	}
}

static void _ApplyVelocityFromDirection(const PlayerComponent& player, PhysicsComponent& physics, const Camera& camera)
{
	glm::vec3 velocity(0.0f, 0.0f, 0.0f);
	glm::vec3 cameraForward = glm::normalize(camera.GetFront());
	glm::vec3 cameraRight = glm::normalize(camera.GetRight());

	if (player.mMovementInput & MovementInput::Forward)
	{
		velocity += cameraForward;
	}
	if (player.mMovementInput & MovementInput::Backward)
	{
		velocity -= cameraForward;
	}
	
	if (player.mMovementInput & MovementInput::Left)
	{
		velocity += cameraRight;
	}
	if (player.mMovementInput & MovementInput::Right)
	{
		velocity -= cameraRight;
	}

	if (glm::length(velocity) > 0.0f)
	{
		velocity = glm::normalize(velocity);
	}
	physics.mVelocity = velocity;
}

static void _ApplyMovementForce(entt::entity entityId, PhysicsSystem& physicsSystem, const PhysicsComponent& physics, TransformComponent& transform)
{
	auto rigidBody = physicsSystem.GetRigidbody(entityId);
	if (rigidBody)
	{
		glm::vec3 moveDir = physics.mVelocity;
		if (glm::length(moveDir) < 0.1f)
		{
			return;
		}

		// Turn towards movement
		glm::vec3 flatDir = glm::normalize(glm::vec3(moveDir.x, 0.0f, moveDir.z));
		float angle = atan2(-flatDir.x, -flatDir.z); // stays in radians
		transform.mQueuedRotation = glm::angleAxis(angle, glm::vec3(0.0f, 1.0f, 0.0f));
		
		btVector3 moveVelocity(moveDir.x * speed, 0, moveDir.z * speed);
		moveVelocity = _ClipWallMovement(moveVelocity, physicsSystem.GetContactNormals(*rigidBody));
		moveVelocity.setY(rigidBody->getLinearVelocity().y());
		rigidBody->activate(true);
		rigidBody->setLinearVelocity(moveVelocity);
	}
}

static void _UpdateMovementAnim(AnimationComponent& anim, const PhysicsComponent& physics)
{
	if (glm::length(physics.mVelocity) > 0.0f)
	{
		anim.TryTriggerAnimation(2);
	}
	else
	{
		anim.TryTriggerAnimation(-1);
	}
}
