#ifndef DALI_INTERNAL_CORE_H
#define DALI_INTERNAL_CORE_H

/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

// INTERNAL INCLUDES
#include <dali/devel-api/common/owner-container.h>
#include <dali/integration-api/core-enumerations.h>
#include <dali/internal/common/owner-pointer.h>
#include <dali/internal/event/common/object-registry-impl.h>
#include <dali/internal/event/common/scene-impl.h>
#include <dali/public-api/common/dali-string-view.h>
#include <dali/public-api/common/dali-vector.h>
#include <dali/public-api/object/ref-object.h>
#include <dali/public-api/update/update-proxy.h>

namespace DALI_NAMESPACE
{
class FrameCallbackInterface;

namespace Graphics
{
class Controller;
}

namespace Integration
{
class Processor;
class RenderController;
class PlatformAbstraction;
class UpdateStatus;
class RenderStatus;
class ScenePreRenderStatus;
struct Event;
struct TouchEvent;
} // namespace Integration

namespace Internal
{
class ActorLanguageTable;
class NotificationManager;
class AnimationPlaylist;
class PropertyNotificationManager;
class EventProcessor;
class GestureEventProcessor;
class ShaderFactory;
class TouchResampler;
class RelayoutController;
class EventThreadServices;

namespace SceneGraph
{
class MemoryPoolCollection;
class UpdateManager;
class RenderManager;
class RenderTaskProcessor;
} // namespace SceneGraph

/**
 * Internal class for Dali::Integration::Core
 */
class Core : public EventThreadServices
{
public:
  /**
   * Create and initialise a new Core instance
   */
  Core(Integration::RenderController&    renderController,
       Integration::PlatformAbstraction& platform,
       Graphics::Controller&             graphicsController,
       Integration::CorePolicyFlags      corePolicy);

  /**
   * Destructor
   */
  ~Core() override;

  /**
   * @copydoc Dali::Integration::Core::Initialize()
   */
  void Initialize();

  /**
   * @copydoc Dali::Integration::Core::ContextCreated()
   */
  void ContextCreated();

  /**
   * @copydoc Dali::Integration::Core::ContextDestroyed()
   */
  void ContextDestroyed();

  /**
   * @copydoc Dali::Integration::Core::SetMinimumFrameTimeInterval(uint32_t)
   */
  void SetMinimumFrameTimeInterval(uint32_t interval);

  /**
   * @copydoc Dali::Integration::Core::Update()
   */
  void Update(float elapsedSeconds, uint32_t lastVSyncTimeMilliseconds, uint32_t nextVSyncTimeMilliseconds, Integration::UpdateStatus& status, bool renderToFboEnabled, bool isRenderingToFbo, bool uploadOnly);

  /**
   * @copydoc Dali::Integration::Core::PreRender()
   */
  void PreRender(Integration::RenderStatus& status, bool forceClear);

  /**
   * @copydoc Dali::Integration::Core::PreRenderScene()
   */
  void PreRenderScene(Integration::Scene& scene, Integration::ScenePreRenderStatus& status, std::vector<BoundsInteger>& damagedRects);

  /**
   * @copydoc Dali::Integration::Core::RenderScene()
   */
  void RenderScene(Integration::RenderStatus& status, Integration::Scene& scene, bool renderToFbo);

  /**
   * @copydoc Dali::Integration::Core::RenderScene()
   */
  void RenderScene(Integration::RenderStatus& status, Integration::Scene& scene, bool renderToFbo, BoundsInteger& clippingRect);

  /**
   * @copydoc Dali::Integration::Core::ClearScene()
   */
  void ClearScene(Integration::Scene scene);

  /**
   * @copydoc Dali::Integration::Core::Render()
   */
  void PostRender();

  /**
   * @copydoc Dali::Integration::Core::SceneCreated()
   */
  void SceneCreated();

  /**
   * @copydoc Dali::Integration::Core::SceneDestroyed()
   */
  void SceneDestroyed();

  /**
   * @copydoc Dali::Integration::Core::SetDefaultLanguage()
   */
  void SetDefaultLanguage(Dali::StringView language);

  /**
   * @copydoc Dali::Integration::Core::SetDefaultLayoutDirection()
   */
  void SetDefaultLayoutDirection(LayoutDirection::Type direction);

  /**
   * @copydoc Dali::Integration::Core::QueueEvent(const Integration::Event&)
   */
  void QueueEvent(const Integration::Event& event);

  /**
   * @copydoc Dali::Integration::Core::ForceRelayout()
   */
  void ForceRelayout();

  /**
   * @copydoc Dali::Integration::Core::ProcessEvents()
   */
  void ProcessEvents();

  /**
   * @copydoc Dali::Integration::Core::GetMaximumUpdateCount()
   */
  uint32_t GetMaximumUpdateCount() const;

  /**
   * @copydoc Dali::Integration::Core::ChangeCorePolicy()
   */
  void ChangeCorePolicy(Integration::CorePolicyFlags corePolicy);

  /**
   * @copydoc Dali::Integration::Core::ChangeGraphicsController()
   */
  void ChangeGraphicsController(Graphics::Controller& graphicsController);

  /**
   * @copydoc Dali::Integration::Core::PreInitializeCompleted()
   */
  void PreInitializeCompleted();

  /**
   * @copydoc Dali::Integration::Core::RegisterProcessor
   */
  void RegisterProcessor(Integration::Processor& processor, bool postProcessor = false);

  /**
   * @copydoc Dali::Integration::Core::UnregisterProcessor
   */
  void UnregisterProcessor(Dali::Integration::Processor& processor, bool postProcessor = false);

  /**
   * @copydoc Dali::Integration::Core::RegisterProcessorOnce
   */
  void RegisterProcessorOnce(Integration::Processor& processor, bool postProcessor = false);

  /**
   * @copydoc Dali::Integration::Core::UnregisterProcessorOnce
   */
  void UnregisterProcessorOnce(Dali::Integration::Processor& processor, bool postProcessor = false);

  /**
   * @copydoc Dali::Integration::Core::AddFrameCallback()
   */
  void AddFrameCallback(FrameCallbackInterface& frameCallback, Actor& rootActor);

  /**
   * @copydoc Dali::Integration::Core::AddFrameCallback()
   */
  void AddGlobalFrameCallback(FrameCallbackInterface& frameCallback);

  /**
   * @copydoc Dali::Integration::Core::RemoveFrameCallback()
   */
  void RemoveFrameCallback(FrameCallbackInterface& frameCallback);

  /**
   * @copydoc Dali::Integration::Core::NotifyFrameCallback
   */
  Dali::UpdateProxy::NotifySyncPoint NotifyFrameCallback(FrameCallbackInterface& frameCallback);

  /**
   * @copydoc Dali::Internal::ThreadLocalStorage::AddScene()
   */
  void AddScene(Scene* scene);

  /**
   * @copydoc Dali::Internal::ThreadLocalStorage::RemoveScene()
   */
  void RemoveScene(Scene* scene);

  /**
   * @brief Gets the Object registry.
   * @return A reference to the object registry
   */
  ObjectRegistry& GetObjectRegistry() const;

  /**
   * Log the capacity of DALi memory pools
   */
  void LogMemoryPools() const;

  /**
   * @copydoc Dali::Integration::Core::KeepRendering()
   */
  void KeepRendering(float durationSeconds);

  /**
   * @copydoc Dali::Integration::Core::SetRenderingBehavior()
   */
  void SetRenderingBehavior(Integration::RenderingBehavior renderingBehavior);

  /**
   * @copydoc Dali::Integration::Core::GetRenderingBehavior()
   */
  Integration::RenderingBehavior GetRenderingBehavior() const;

public: // Implementation of EventThreadServices
  /**
   * @copydoc EventThreadServices::RegisterObject
   */
  void RegisterObject(BaseObject* object) override;

  /**
   * @copydoc EventThreadServices::UnregisterObject
   */
  void UnregisterObject(BaseObject* object) override;

  /**
   * @copydoc EventThreadServices::GetUpdateManager
   */
  SceneGraph::UpdateManager& GetUpdateManager() override;

  /**
   * @copydoc EventThreadServices::GetRenderController
   */
  Integration::RenderController& GetRenderController() override;

  /**
   * @copydoc EventThreadServices::ReserveMessageSlot
   */
  uint32_t* ReserveMessageSlot(uint32_t size) override;

  using SceneContainer = std::vector<ScenePtr>;

  /**
   * @copydoc Dali::Internal::ThreadLocalStorage::GetScenes()
   */
  const SceneContainer& GetScenes() const;

private:
  /**
   * Run each registered processor
   */
  void RunProcessors();

  /**
   * Run each registered postprocessor
   */
  void RunPostProcessors();

  /**
   * Unregister all processors and post processors (include once) what we registered before.
   */
  void UnregisterProcessors();

  /**
   * Run registered processors, and relayout, and flush messages
   */
  void RelayoutAndFlush(SceneContainer& scenes);

  // for use by ThreadLocalStorage

  /**
   * Returns the platform abstraction.
   * @return A reference to the platform abstraction.
   */
  Integration::PlatformAbstraction& GetPlatform();

  /**
   * Returns the render manager.
   * @return A reference to the render manager.
   */
  SceneGraph::RenderManager& GetRenderManager();

  /**
   * Returns the notification manager.
   * @return A reference to the Notification Manager.
   */
  NotificationManager& GetNotificationManager();

  /**
   * Returns the Shader factory
   * @return A reference to the Shader binary factory.
   */
  ShaderFactory& GetShaderFactory();

  /**
   * Returns the gesture event processor.
   * @return A reference to the gesture event processor.
   */
  GestureEventProcessor& GetGestureEventProcessor();

  /**
   * Return the relayout controller
   * @Return Return a reference to the relayout controller
   */
  RelayoutController& GetRelayoutController();

  /**
   * @brief Gets the event thread services.
   * @return A reference to the event thread services
   */
  EventThreadServices& GetEventThreadServices();

  /**
   * @brief Gets the property notification manager.
   * @return A reference to the property notification manager
   */
  PropertyNotificationManager& GetPropertyNotificationManager() const;

  /**
   * @brief Gets the animation play list.
   * @return A reference to the animation play list
   */
  AnimationPlaylist& GetAnimationPlaylist() const;

  /**
   * @brief Gets the table of the actor languages.
   * @return A reference to the actor language table
   */
  ActorLanguageTable& GetActorLanguageTable();

  /**
   * @brief Returns GraphicsConfig
   * @return A reference to the GraphicsConfig struct.
   */
  Integration::GraphicsConfig& GetGraphicsConfig() const;

  const SceneGraph::MemoryPoolCollection& GetMemoryPools() const
  {
    return *mMemoryPoolCollection.Get();
  }

private:
  /**
   * Undefined copy and assignment operators
   */
  Core(const Core& core)            = delete; // No definition
  Core& operator=(const Core& core) = delete; // No definition

  /**
   * Create Thread local storage
   */
  void CreateThreadLocalStorage();

private:
  Integration::RenderController&    mRenderController; ///< Reference to Render controller to tell it to keep rendering
  Integration::PlatformAbstraction& mPlatform;         ///< The interface providing platform specific services.

  OwnerPointer<AnimationPlaylist>           mAnimationPlaylist;           ///< For 'Fire and forget' animation support
  OwnerPointer<PropertyNotificationManager> mPropertyNotificationManager; ///< For safe signal emmision of property changed notifications
  IntrusivePtr<RelayoutController>          mRelayoutController;          ///< Size negotiation relayout controller

  OwnerPointer<SceneGraph::MemoryPoolCollection> mMemoryPoolCollection;  ///< collection of SceneGraph memory pool
  OwnerPointer<SceneGraph::RenderTaskProcessor>  mRenderTaskProcessor;   ///< Handles the processing of render tasks
  OwnerPointer<SceneGraph::RenderManager>        mRenderManager;         ///< Render manager
  OwnerPointer<SceneGraph::UpdateManager>        mUpdateManager;         ///< Update manager
  OwnerPointer<ShaderFactory>                    mShaderFactory;         ///< Shader resource factory
  OwnerPointer<NotificationManager>              mNotificationManager;   ///< Notification manager
  OwnerPointer<GestureEventProcessor>            mGestureEventProcessor; ///< The gesture event processor
  Dali::Vector<Integration::Processor*>          mProcessors;            ///< Registered processors (not owned)
  Dali::Vector<Integration::Processor*>          mPostProcessors;        ///< Registered post processors those will called after relayout(not owned)
  Dali::Vector<Integration::Processor*>          mProcessorsOnce[2];     ///< Registered processors for once (not owned)
  Dali::Vector<Integration::Processor*>          mPostProcessorsOnce[2]; ///< Registered post processors for once. those will called after relayout(not owned)

  SceneContainer mScenes; ///< A container of scenes that bound to a surface for rendering, owned by Core

  // The object registry
  ObjectRegistryPtr mObjectRegistry;

  OwnerPointer<ActorLanguageTable> mActorLanguageTable; ///< Explicit languages, language signals and the default language of the actors

  Integration::RenderingBehavior mRenderingBehavior{Integration::RenderingBehavior::IF_REQUIRED}; ///< The current rendering behavior

  uint32_t mProcessorOnceIndex : 1;     ///< Index of the once processor in mProcessorsOnce
  uint32_t mPostProcessorOnceIndex : 1; ///< Index of the once processor in mProcessorsOnce

  bool mProcessingEvent : 1;           ///< True during ProcessEvents()
  bool mProcessorUnregistered : 1;     ///< True if the processor is unregistered during RunProcessors()
  bool mPostProcessorUnregistered : 1; ///< True if the post-processor is unregistered during RunPostProcessors()
  bool mRelayoutFlush : 1;             ///< True during RelayoutAndFlush()

  friend class ThreadLocalStorage;
};

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_CORE_H
