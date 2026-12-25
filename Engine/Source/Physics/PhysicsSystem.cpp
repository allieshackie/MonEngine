#include "Core/World.h"
#include "Entity/Entity.h"
#include "Entity/Components/CollisionComponent.h"
#include "Entity/Components/ModelComponent.h"
#include "Entity/Components/PhysicsComponent.h"
#include "Entity/Components/ScriptComponent.h"
#include "Entity/Components/TransformComponent.h"
#include "Entity/Components/TriggerVolumeComponent.h"
#include "Graphics/Core/Node.h"
#include "Graphics/Core/ResourceManager.h"

#include "PhysicsSystem.h"

PhysicsSystem::PhysicsSystem(RenderSystem& renderSystem, ResourceManager& resourceManager, EventPublisher& eventPublisher)
	: mResourceManager(resourceManager), mEventPublisher(eventPublisher)
{
	mBroadPhase = std::make_unique<btDbvtBroadphase>();
	mConstraintSolver = std::make_unique<btSequentialImpulseConstraintSolver>();

	mCollisionConfiguration = std::make_unique<btDefaultCollisionConfiguration>();
	mCollisionDispatcher = std::make_unique<btCollisionDispatcher>(mCollisionConfiguration.get());
	mDynamicWorld = std::make_unique<btDiscreteDynamicsWorld>(mCollisionDispatcher.get(),
	                                                          mBroadPhase.get(),
	                                                          mConstraintSolver.get(),
	                                                          mCollisionConfiguration.get());

	mDynamicWorld->setGravity(mGravityConst);

	eventPublisher.AddWorldCreatedListener(
		[this](std::weak_ptr<World> world) {
			mQueueFlush = true;
			if (const auto worldShared = world.lock())
			{
				EntityEventFunc func = [this](entt::entity entityId)
				{
					mEntitiesToInitialize.push_back(entityId);
				};
				worldShared->ConnectOnConstruct<CollisionComponent>(func);
				worldShared->ConnectOnConstruct<TriggerVolumeComponent>(func);

				EntityEventFunc removeCollider = [this](entt::entity entityId)
				{
					_RemovePhysicsBody(entityId);
				};
				worldShared->ConnectOnDestroy<CollisionComponent>(removeCollider);

				EntityEventFunc removeTrigger = [this](entt::entity entityId)
				{
					_RemoveTrigger(entityId);
				};
				worldShared->ConnectOnDestroy<TriggerVolumeComponent>(removeTrigger);
			}
			mWorld = world;
		}
	);

	// Uncomment to turn on debug draw
	//mPhysicsDebugDraw = std::make_unique<PhysicsDebugDraw>(renderSystem);
	//mDynamicWorld->setDebugDrawer(mPhysicsDebugDraw.get());
	//mDynamicWorld->getDebugDrawer()->setDebugMode(btIDebugDraw::DBG_DrawWireframe | btIDebugDraw::DBG_DrawAabb);
}

void PhysicsSystem::FixedUpdate(float dt)
{
	if (mQueueFlush)
	{
		mQueueFlush = false;
		Flush();
	}

	for (auto it = mEntitiesToInitialize.begin(); it != mEntitiesToInitialize.end();)
	{
		if (const auto worldShared = mWorld.lock())
		{
			_RegisterPhysicsBody(*it);
			it = mEntitiesToInitialize.erase(it);
		}
		else
		{
			++it;
		}
	}

	if (const auto world = mWorld.lock())
	{
		const auto view = world->GetRegistry().view<CollisionComponent, TransformComponent>();
		view.each([this](entt::entity entityId, auto& collider, auto& transform)
		{
			auto rigidBody = GetRigidbody(entityId);
			if (collider.mIsDynamic && rigidBody != nullptr)
			{
				const auto& size = transform.mSize;

				btTransform worldTransform;
				rigidBody->getMotionState()->getWorldTransform(worldTransform);

				btVector3 pos = worldTransform.getOrigin();
				transform.mPosition = {pos.x(), pos.y() - (size.y / 2), pos.z()};
			}
		});
	}

	_UpdateTriggers();

	mDynamicWorld->stepSimulation(dt, 10, 1.0f / 60.0f);
}

void PhysicsSystem::Update(float dt)
{
	if (mPhysicsDebugDraw)
	{
		mDynamicWorld->debugDrawWorld();
	}
}

btRigidBody* PhysicsSystem::GetRigidbody(entt::entity entityId)
{
	auto it = mPhysicsObjects.find(entityId);
	if (it != mPhysicsObjects.end())
	{
		return (*it).second.mRigidBody.get();
	}

	return nullptr;
}

bool PhysicsSystem::Raycast(btVector3 start, btVector3 end)
{
	btCollisionWorld::ClosestRayResultCallback rayCallback(start, end);
	mDynamicWorld->rayTest(start, end, rayCallback);
	return rayCallback.hasHit();
}

std::vector<btVector3> PhysicsSystem::GetContactNormals(const btRigidBody& body) const
{
	constexpr btScalar kContactTolerance = 0.05f;
	std::vector<btVector3> normals;

	for (int i = 0; i < mCollisionDispatcher->getNumManifolds(); ++i)
	{
		const auto* manifold = mCollisionDispatcher->getManifoldByIndexInternal(i);
		const auto* bodyA = manifold->getBody0();
		const auto* bodyB = manifold->getBody1();
		const bool bodyIsA = bodyA == &body;
		const bool bodyIsB = bodyB == &body;
		if (!bodyIsA && !bodyIsB)
		{
			continue;
		}

		if (!bodyA->hasContactResponse() || !bodyB->hasContactResponse())
		{
			continue;
		}

		for (int j = 0; j < manifold->getNumContacts(); ++j)
		{
			const auto& contact = manifold->getContactPoint(j);
			if (contact.getDistance() <= kContactTolerance)
			{
				btVector3 normal = contact.m_normalWorldOnB;
				// Normal points from body B toward body A
				if (!bodyIsA)
				{
					normal = -normal;
				}
				normals.push_back(normal);
			}
		}
	}

	return normals;
}

void PhysicsSystem::Flush()
{
	for (auto& [entity, obj] : mPhysicsObjects)
	{
		if (obj.mRigidBody)
		{
			mDynamicWorld->removeRigidBody(obj.mRigidBody.get());
		}
	}

	mPhysicsObjects.clear();

	for (auto& [entity, trigger] : mTriggerObjects)
	{
		if (trigger.mGhostObject)
		{
			mDynamicWorld->removeCollisionObject(trigger.mGhostObject.get());
		}
	}

	mTriggerObjects.clear();
}

void PhysicsSystem::_RemovePhysicsBody(entt::entity entityId)
{
	const auto it = mPhysicsObjects.find(entityId);
	if (it == mPhysicsObjects.end())
	{
		return;
	}
	if (it->second.mRigidBody)
	{
		mDynamicWorld->removeRigidBody(it->second.mRigidBody.get());
	}
	mPhysicsObjects.erase(it);
}

void PhysicsSystem::_RemoveTrigger(entt::entity entityId)
{
	const auto it = mTriggerObjects.find(entityId);
	if (it == mTriggerObjects.end())
	{
		return;
	}
	if (it->second.mGhostObject)
	{
		mDynamicWorld->removeCollisionObject(it->second.mGhostObject.get());
	}
	mTriggerObjects.erase(it);
}

btQuaternion PhysicsSystem::_ConvertDegreesToQuat(glm::vec3 rot)
{
	const auto radianConversion = glm::radians(rot);
	btQuaternion q;
	q.setEuler(radianConversion.y, radianConversion.x, radianConversion.z);

	return q;
}

void PhysicsSystem::_RegisterPhysicsBody(entt::entity entityId)
{
	if (const auto worldShared = mWorld.lock())
	{
		if (Entity* entity = worldShared->GetEntityForId(entityId))
		{
			if (entity->TryGetComponent<TriggerVolumeComponent>())
			{
				_RegisterTrigger(entityId, entity);
			}
			else if (entity->TryGetComponent<CollisionComponent>())
			{
				_RegisterCollider(entityId, entity);
			}
		}
	}
}

void PhysicsSystem::_RegisterCollider(entt::entity entityId, Entity* entity)
{
	const auto& transform = entity->GetComponent<TransformComponent>();
	auto& collider = entity->GetComponent<CollisionComponent>();
	const auto& mesh = entity->GetComponent<ModelComponent>();

	const auto physics = entity->TryGetComponent<PhysicsComponent>();
	const auto& position = transform.mPosition;
	const auto& size = transform.mSize;
	const auto& model = mResourceManager.GetModel(mesh.mModelPath);
	glm::vec3 worldBounds = model.CalculateWorldBounds(size) + collider.mSize;
	glm::vec3 halfExtents = worldBounds * 0.5f;
	glm::vec3 modelCenter = (model.GetMaxBounds() + model.GetMinBounds()) * 0.5f;
	glm::vec3 scale = model.CalculateModelScaling(size);
	glm::vec3 scaledCenter = modelCenter * scale;

	PhysicsObject object;

	switch (collider.mColliderShape)
	{
		case ColliderShapes::BOX:
			object.mShape = std::make_unique<btBoxShape>(btVector3{ halfExtents.x, halfExtents.y, halfExtents.z });
			break;
		case ColliderShapes::SPHERE:
			object.mShape = std::make_unique<btSphereShape>(halfExtents.x);
			break;
		case ColliderShapes::CAPSULE:
		{

			float capsuleHeight = std::max(kMinCapsuleHeight, worldBounds.y - (halfExtents.x * 2.0f));
			object.mShape = std::make_unique<btCapsuleShape>(halfExtents.x, capsuleHeight);
			break;
		}
		case ColliderShapes::CONVEX:
		{
			auto convex = std::make_unique<btConvexHullShape>();
			for (const auto& modelMesh : model.GetMeshes())
			{
				for (const auto& v : modelMesh->mVertices)
				{
					auto convexPos = btVector3(v.position.x, v.position.y - halfExtents.y, v.position.z) * btVector3(
						halfExtents.x, halfExtents.y, halfExtents.z);
					convex->addPoint(convexPos);
				}
			}
			object.mShape = std::move(convex);
			break;
		}
		case ColliderShapes::TRI_MESH:
		{
			const auto& meshes = model.GetMeshes();
			object.mTriangleMesh = std::make_unique<btTriangleMesh>();
			for (const auto& mesh : meshes)
			{
				const auto& verts = mesh->mVertices;
				const auto& indices = mesh->mIndices;
				for (int i = 0; i + 2 < indices.size(); i += 3)
				{
					auto& v0 = verts[indices[i]].position;
					auto& v1 = verts[indices[i + 1]].position;
					auto& v2 = verts[indices[i + 2]].position;

					object.mTriangleMesh->addTriangle(
						btVector3(v0.x * scale.x, v0.y * scale.y, v0.z * scale.z),
						btVector3(v1.x * scale.x, v1.y * scale.y, v1.z * scale.z),
						btVector3(v2.x * scale.x, v2.y * scale.y, v2.z * scale.z)
					);
				}
			}

			object.mShape = std::make_unique<btBvhTriangleMeshShape>(object.mTriangleMesh.get(), true);
			break;
		}
	}

	btScalar mass(0);
	btVector3 localInertia(0, 0, 0);

	// If physics component exists, dynamic collider
	if (physics != nullptr && object.mShape != nullptr)
	{
		mass = physics->mMass;
		object.mShape->calculateLocalInertia(mass, localInertia);
		collider.mIsDynamic = true;
	}

	float originY = collider.mColliderShape == ColliderShapes::TRI_MESH ? position.y : position.y - (scaledCenter.y / 2);

	btTransform boxTransform;
	boxTransform.setIdentity();
	boxTransform.setOrigin(btVector3(
		position.x + scaledCenter.x,
		originY,
		position.z + scaledCenter.z
	));
	boxTransform.setRotation(transform.ToBulletQuat());

	object.mMotionState = std::make_unique<btDefaultMotionState>(boxTransform);
	const btRigidBody::btRigidBodyConstructionInfo rbInfo(mass, object.mMotionState.get(), object.mShape.get(), localInertia);

	assert(object.mRigidBody == nullptr);

	object.mRigidBody = std::make_unique<btRigidBody>(rbInfo);
	if (physics != nullptr)
	{
		object.mRigidBody->setFriction(1.0f);
		object.mRigidBody->setDamping(0.9f, 0.9f);
		object.mRigidBody->setAngularFactor(btVector3(0, 0, 0));
		object.mRigidBody->setUserPointer(entity);
	}
	mDynamicWorld->addRigidBody(object.mRigidBody.get());

	//std::cout << "Add Rigidbody: " << std::endl;
	//std::cout << object.mRigidBody->getBroadphaseProxy()->m_clientObject << std::endl;

	mPhysicsObjects[entityId] = std::move(object);
}

void PhysicsSystem::_RegisterTrigger(entt::entity entityId, Entity* entity)
{
	const auto& transform = entity->GetComponent<TransformComponent>();
	const auto& triggerVolume = entity->GetComponent<TriggerVolumeComponent>();
	const auto& position = transform.mPosition;

	btTransform boxTransform;
	boxTransform.setIdentity();
	boxTransform.setOrigin(btVector3(position.x, position.y, position.z));
	boxTransform.setRotation(transform.ToBulletQuat());

	TriggerObject object;

	object.mShape = std::make_unique<btBoxShape>(btVector3{ triggerVolume.mSize.x, triggerVolume.mSize.y, triggerVolume.mSize.z });

	object.mGhostObject = std::make_unique<btGhostObject>();
	object.mGhostObject->setCollisionShape(object.mShape.get());
	object.mGhostObject->setWorldTransform(boxTransform);
	object.mGhostObject->setCollisionFlags(btCollisionObject::CF_NO_CONTACT_RESPONSE);
	object.mGhostObject->setUserPointer(entity);

	mDynamicWorld->addCollisionObject(object.mGhostObject.get(), btBroadphaseProxy::SensorTrigger, btBroadphaseProxy::AllFilter & ~btBroadphaseProxy::SensorTrigger);
	mDynamicWorld->getBroadphase()->getOverlappingPairCache()->setInternalGhostPairCallback(new btGhostPairCallback());

	mTriggerObjects[entityId] = std::move(object);
}

void PhysicsSystem::_UpdateTriggers()
{
	for (auto& [entity, trigger] : mTriggerObjects)
	{
		std::unordered_set<Entity*> currentOverlaps;

		if (trigger.mGhostObject)
		{
			int count = trigger.mGhostObject->getNumOverlappingObjects();
			for (int i = 0; i < count; i++)
			{
				btCollisionObject* object = trigger.mGhostObject->getOverlappingObject(i);
				if (object && object->getUserPointer())
				{
					currentOverlaps.insert(static_cast<Entity*>(object->getUserPointer()));
				}
			}
		}

		for (Entity* other : currentOverlaps)
		{
			if (trigger.mPreviousOverlaps.find(other) == trigger.mPreviousOverlaps.end())
			{
				if (const auto world = mWorld.lock())
				{
					world->NotifyPhysicsEvent(PhysicsEventType::TriggerEnter, entity, other->GetId());
				}
			}
			else
			{
				// Trigger stay
			}
		}

		for (Entity* other : trigger.mPreviousOverlaps)
		{
			if (currentOverlaps.find(other) == currentOverlaps.end())
			{
				if (const auto world = mWorld.lock())
				{
					world->NotifyPhysicsEvent(PhysicsEventType::TriggerExit, entity, other->GetId());
				}
			}
		}

		trigger.mPreviousOverlaps = std::move(currentOverlaps);
	}
}
