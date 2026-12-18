#ifndef DALI_INTERNAL_SCENE_H
#define DALI_INTERNAL_SCENE_H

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
#include <dali/integration-api/scene.h>
#include <dali/internal/common/owner-pointer.h>
#include <dali/internal/event/actors/layer-impl.h>
#include <dali/internal/event/events/event-processor.h>
#include <dali/internal/event/render-tasks/render-task-defaults.h>
#include <dali/public-api/actors/layer.h>
#include <dali/public-api/math/vector2.h>
#include <dali/public-api/render-tasks/render-task-list.h>

namespace DALI_NAMESPACE
{
namespace Integration
{
struct Event;

}

namespace Internal
{
namespace SceneGraph
{
class Scene;
} // namespace SceneGraph

class EventProcessor;
class Layer;
class LayerList;
class CameraActor;
class RenderTaskList;
class FrameBuffer;

using FrameBufferPtr = IntrusivePtr<FrameBuffer>;
using ScenePtr       = IntrusivePtr<Scene>;

/**
 * @brief Scene creates a "world" that can be bound to a surface for rendering.
 */
class Scene : public BaseObject, public RenderTaskDefaults
{
public:
  /**
   * @copydoc Dali::Integration::Scene::New
   */
  static ScenePtr New(const Graphics::RenderTargetCreateInfo& createInfo, Size size,
                      int32_t windowOrientation = 0, int32_t screenOrientation = 0,
                      ScenePolicyFlagBits flags = ScenePolicyFlagBits::NONE);

  /**
   * @copydoc Dali::Integration::Scene::Add
   */
  void Add(Actor& actor);

  /**
   * @copydoc Dali::Integration::Scene::Remove
   */
  void Remove(Actor& actor);

  /**
   * @copydoc Dali::Integration::Scene::Show
   */
  void Show();

  /**
   * @copydoc Dali::Integration::Scene::Hide
   */
  void Hide();

  /**
   * @copydoc Dali::Integration::Scene::IsVisible
   */
  bool IsVisible() const;

  /**
   * @copydoc Dali::Integration::Scene::IsCurrentlyVisible
   */
  bool IsCurrentlyVisible() const;

  /**
   * @copydoc Dali::Integration::Scene::RequestFullUpdate
   */
  void RequestFullUpdate();

  /**
   * @copydoc Dali::Integration::Scene::SetForceRendering
   */
  void SetForceRendering(uint32_t frameCount);

  /**
   * @copydoc Dali::Integration::Scene::GetSize
   */
  Size GetSize() const;

  /**
   * @copydoc Dali::Integration::Scene::SetDpi
   */
  void SetDpi(Vector2 dpi);

  /**
   * @copydoc Dali::Integration::Scene::GetDpi
   */
  Vector2 GetDpi() const;

  /**
   * @copydoc Dali::Integration::Scene::GetRenderTaskList
   */
  RenderTaskList& GetRenderTaskList() const;

  /**
   * @copydoc Dali::Integration::Scene::GetRootLayer
   */
  Dali::Layer GetRootLayer() const;

  /**
   * @brief Sets the default layout direction on the root layer if the root layer inherits its layout direction.
   * @see Dali::Integration::Core::SetDefaultLayoutDirection()
   */
  void ApplyDefaultLayoutDirection();

  /**
   * @copydoc Dali::Integration::Scene::GetOverlayLayer
   */
  Dali::Layer GetOverlayLayer();

  /**
   * @copydoc Dali::Integration::Scene::GetLayerCount
   */
  uint32_t GetLayerCount() const;

  /**
   * @copydoc Dali::Integration::Scene::GetLayer
   */
  Dali::Layer GetLayer(uint32_t depth) const;

  /**
   * Notify the surface has been resized.
   *
   * @param[in] width The new width of the set surface
   * @param[in] height The new height of the set surface
   */
  void SurfaceResized(float width, float height);

  /**
   * @copydoc Dali::Integration::Scene::SurfaceReplaced
   */
  void SurfaceReplaced();

  /**
   * @copydoc Dali::Integration::Scene::RemoveSceneObject
   */
  void RemoveSceneObject();

  /**
   * @copydoc Dali::Integration::Scene::Discard
   */
  void Discard();

  /**
   * Retrieve the ordered list of on-scene layers.
   * @return The layer-list.
   */
  LayerList& GetLayerList() const;

  /**
   * Request that the depth tree is rebuilt
   */
  void RequestRebuildDepthTree();

  /**
   * This function is called when an event is queued.
   * @param[in] event A event to queue.
   */
  void QueueEvent(const Integration::Event& event);

  /**
   * This function is called by Core when events are processed.
   */
  void ProcessEvents();

  /**
   * This function is called by Core when sending a interrupted event to a specific actor.
   * @param[in] actor The actor on which the event should occur.
   */
  void SendInterruptedEvents(Dali::Internal::Actor* actor);

  /**
   * Rebuilds the depth tree at the end of the event frame if
   * it was requested this frame.
   */
  void RebuildDepthTree();

  /**
   * @brief Sets the background color of the render surface.
   * @param[in] color The new background color
   */
  void SetBackgroundColor(const Vector4& color);

  /**
   * @brief Gets the background color of the render　surface.
   * @return The background color
   */
  Vector4 GetBackgroundColor() const;

  void SetOverlayContent()
  {
    mOverlayContentCount++;
  }

  void RemoveOverlayContent()
  {
    mOverlayContentCount--;
  }

  bool HasOverlayContent() const
  {
    return !!mOverlayContentCount;
  }

  /**
   * @brief Get the Scene scene graph object
   *
   * @return the Scene scene graph object
   */
  SceneGraph::Scene* GetSceneObject() const;

  /**
   * Notify the surface has been rotated.
   * When the device is rotated or the rotation event is received by display manager,
   * this function will be called by window implementation.
   *
   * @param[in] width The width of rotated surface
   * @param[in] height The height of rotated surface
   * @param[in] windowOrientation the current window orientation
   * @param[in] screenOrientation the current screen orientation
   */
  void SurfaceRotated(float width, float height, int32_t windowOrientation, int32_t screenOrientation);

  /**
   * @copydoc Dali::Integration::Scene::SetRotationCompletedAcknowledgement
   */
  void SetRotationCompletedAcknowledgement();

  /**
   * @copydoc Dali::Integration::Scene::IsRotationCompletedAcknowledgementSet
   */
  bool IsRotationCompletedAcknowledgementSet() const;

  /**
   * @copydoc Dali::Integration::Scene::GetCurrentSurfaceOrientation
   */
  int32_t GetCurrentSurfaceOrientation() const;

  /**
   * @copydoc Dali::Integration::Scene::GetCurrentScreenOrientation
   */
  int32_t GetCurrentScreenOrientation() const;

  /**
   * @copydoc Dali::Integration::Scene::GetCurrentSurfaceRect
   */
  const BoundsInteger& GetCurrentSurfaceRect() const;

  /**
   * @copydoc Dali::Integration::Scene::GetSurfaceRectChangedCount
   */
  uint32_t GetSurfaceRectChangedCount() const;

  /**
   * @copydoc Dali::Integration::Scene::SetSurfaceRenderTarget
   */
  void SetSurfaceRenderTarget(const Graphics::RenderTargetCreateInfo& renderTargetCreateInfo);

  /**
   * @copydoc Dali::Integration::Scene::SetGeometryHittestEnabled
   */
  void SetGeometryHittestEnabled(bool enabled);

  /**
   * @copydoc Dali::Integration::Scene::IsGeometryHittestEnabled
   */
  bool IsGeometryHittestEnabled() const;

  /**
   * @copydoc Dali::Integration::Scene::GetTouchPropagationType
   */
  Dali::Integration::Scene::TouchPropagationType GetTouchPropagationType() const;

  /**
   * @copydoc Dali::Integration::Scene::SetNativeId
   */
  void SetNativeId(int32_t nativeId);

  /**
   * @copydoc Dali::Integration::Scene::GetNativeId
   */
  int32_t GetNativeId() const;

  /**
   * Sets the last pan gesture state.
   * @param[in] state The pan gesture state.
   */
  void SetLastPanGestureState(Dali::GestureState state);

  /**
   * @copydoc Dali::Integration::Scene::GetLastPanGestureState
   */
  Dali::GestureState GetLastPanGestureState() const;

  /**
   * Used by the EventProcessor to emit key event signals.
   * @param[in] event The key event.
   */
  void EmitKeyEventSignal(const Dali::KeyEvent& event);

  /**
   * Used by the KeyEventProcessor to emit KeyEventGenerated signals.
   * @param[in] event The key event.
   * @return The return is true if KeyEvent is consumed, otherwise false.
   */
  bool EmitKeyEventGeneratedSignal(const Dali::KeyEvent& event);

  /**
   * Used by the KeyEventProcessor to emit InterceptKeyEventSignal signals.
   * @param[in] event The key event.
   * @return The return is true if KeyEvent is consumed, otherwise false.
   */
  bool EmitInterceptKeyEventSignal(const Dali::KeyEvent& event);

  /**
   * Emits the event processing finished signal.
   *
   * @see Dali::Scene::SignalEventProcessingFinished()
   */
  void EmitEventProcessingFinishedSignal();

  /**
   * Emits the touched signal.
   * @param[in] touch The touch event details.
   */
  void EmitTouchEventSignal(const Dali::TouchEvent& touch);

  /**
   * Used by the EventProcessor to emit wheel event signals.
   * @param[in] event The wheel event.
   */
  void EmitWheelEventSignal(const Dali::WheelEvent& event);

  /**
   * Used by the WheelEventProcessor to emit WheelEventGenerated signals.
   * @param[in] event The wheel event.
   * @return The return is true if WheelEvent is consumed, otherwise false.
   */
  bool EmitWheelEventGeneratedSignal(const Dali::WheelEvent& event);

  /**
   * Used by the EventProcessor to emit delayed key event signals.
   * @param[in] event The key event.
   */
  void EmitKeyEventDelayedSignal(const Dali::KeyEvent& event);

  /**
   * @copydoc Dali::Integration::Scene::AddFrameRenderedCallback
   */
  void AddFrameRenderedCallback(std::unique_ptr<CallbackBase> callback, int32_t frameId);

  /**
   * @copydoc Dali::Integration::Scene::AddFramePresentedCallback
   */
  void AddFramePresentedCallback(std::unique_ptr<CallbackBase> callback, int32_t frameId);

  /**
   * @copydoc Dali::Integration::Scene::GetFrameRenderedCallback
   */
  void GetFrameRenderedCallback(Dali::Integration::Scene::FrameCallbackContainer& callbacks);

  /**
   * @copydoc Dali::Integration::Scene::GetFramePresentedCallback
   */
  void GetFramePresentedCallback(Dali::Integration::Scene::FrameCallbackContainer& callbacks);

  /**
   * @copydoc Dali::Integration::Scene::KeepRendering
   */
  void KeepRendering(float durationSeconds);

  void SetDepthBufferEnabled(bool enabled);

  bool IsDepthBufferEnabled() const;

  void SetStencilBufferEnabled(bool enabled);

  bool IsStencilBufferEnabled() const;

  /**
   * @copydoc Dali::Integration::Scene::SetPartialUpdateEnabled()
   */
  void SetPartialUpdateEnabled(bool enabled);

  /**
   * @copydoc Dali::Integration::Scene::IsPartialUpdateEnabled()
   */
  bool IsPartialUpdateEnabled() const;

  /**
   * @copydoc Integration::Scene::KeyEventSignal()
   */
  Integration::Scene::KeyEventSignalType& KeyEventSignal();

  /**
   * @copydoc Integration::Scene::KeyEventGeneratedSignal()
   */
  Integration::Scene::KeyEventGeneratedSignalType& KeyEventGeneratedSignal();

  /**
   * @copydoc Integration::Scene::InterceptKeyEventSignal()
   */
  Integration::Scene::KeyEventGeneratedSignalType& InterceptKeyEventSignal();

  /**
   * @copydoc Integration::Scene::KeyEventSignal()
   */
  Integration::Scene::KeyEventSignalType& KeyEventDelayedSignal();

  /**
   * @copydoc Integration::Scene::SignalEventProcessingFinished()
   */
  Integration::Scene::EventProcessingFinishedSignalType& EventProcessingFinishedSignal();

  /**
   * @copydoc Integration::Scene::TouchEventSignal()
   */
  Integration::Scene::TouchEventSignalType& TouchEventSignal();

  /**
   * @copydoc Integration::Scene::sWheelEventSignal()
   */
  Integration::Scene::WheelEventSignalType& WheelEventSignal();

  /**
   * @copydoc Integration::Scene::WheelEventGeneratedSignal()
   */
  Integration::Scene::WheelEventGeneratedSignalType& WheelEventGeneratedSignal();

public:
  /**
   * From RenderTaskDefaults; retrieve the default root actor.
   * @return The default root actor.
   */
  Actor& GetDefaultRootActor() override;

  /**
   * From RenderTaskDefaults; retrieve the default camera actor.
   * @return The default camera actor.
   */
  CameraActor& GetDefaultCameraActor() const override;

protected:
  /**
   * virtual destructor
   */
  ~Scene() override;

private:
  // Constructor
  Scene();

  /**
   * Second-phase constructor.
   *
   * @param[in] createInfo The render target create info
   * @param[in] size The size of the set surface
   * @param[in] windowOrientation The rotated angle of the set surface for this scene
   * @param[in] screenOrientation The rotated angle of the screen
   * @param[in] flags Scene policy flags
   */
  void Initialize(const Graphics::RenderTargetCreateInfo& createInfo, Size size, int32_t windowOrientation, int32_t screenOrientation, ScenePolicyFlagBits flags);

  // Undefined
  Scene(const Scene&) = delete;

  // Undefined
  Scene& operator=(const Scene& rhs) = delete;

  /**
   * Informs the scene that the set surface has been resized or rotated.
   *
   * @param[in] width The width of rotated surface
   * @param[in] height The height of rotated surface
   * @param[in] windowOrientation the current window orientation
   * @param[in] screenOrientation the current screen orientation
   */
  void ChangedSurface(float width, float height, int32_t windowOrientation, int32_t screenOrientation);

private:
  Internal::SceneGraph::Scene* mSceneObject;

  Size mSize;

  Vector2 mDpi;

  Vector4 mBackgroundColor;

  LayerPtr mRootLayer;

  LayerPtr mOverlayLayer;

  // Ordered list of currently on-scene layers
  OwnerPointer<LayerList> mLayerList;

  IntrusivePtr<CameraActor> mDefaultCamera;

  // The list of render-tasks
  IntrusivePtr<RenderTaskList> mRenderTaskList;

  bool                mDepthTreeDirty : 1; ///< True if the depth tree needs recalculating
  bool                mDepthBufferEnabled : 1;
  bool                mStencilBufferEnabled : 1;
  bool                mPartialUpdateEnabled : 1; ///< True if the partial update is enabled
  bool                mGeometryHittest : 1;      ///< True if the geometry hittest is enabled
  bool                mIsVisible : 1;            ///< True if this Scene is visible
  ScenePolicyFlagBits mScenePolicyFlags{0u};

  EventProcessor mEventProcessor;

  // The Surface's orientation
  int32_t mSurfaceOrientation;

  // The Screen's orientation
  int32_t mScreenOrientation;

  // The native window id
  int32_t mNativeId;

  uint32_t mOverlayContentCount{0u};

  // The pan gesture state
  Dali::GestureState mPanGestureState;

  // The key event signal
  Integration::Scene::KeyEventSignalType          mKeyEventSignal;
  Integration::Scene::KeyEventGeneratedSignalType mKeyEventGeneratedSignal;
  Integration::Scene::KeyEventGeneratedSignalType mInterceptKeyEventSignal;
  Integration::Scene::KeyEventSignalType          mKeyEventDelayedSignal;

  // The event processing finished signal
  Integration::Scene::EventProcessingFinishedSignalType mEventProcessingFinishedSignal;

  // The touch signal
  Integration::Scene::TouchEventSignalType mTouchEventSignal;

  // The wheel event signal
  Integration::Scene::WheelEventSignalType          mWheelEventSignal;
  Integration::Scene::WheelEventGeneratedSignalType mWheelEventGeneratedSignal;
};

} // namespace Internal

// Get impl of handle
inline Internal::Scene& GetImplementation(Dali::Integration::Scene& scene)
{
  DALI_ASSERT_ALWAYS(scene && "Scene handle is empty");
  Dali::RefObject& object = scene.GetBaseObject();
  return static_cast<Internal::Scene&>(object);
}

inline const Internal::Scene& GetImplementation(const Dali::Integration::Scene& scene)
{
  DALI_ASSERT_ALWAYS(scene && "Scene handle is empty");
  const Dali::RefObject& object = scene.GetBaseObject();
  return static_cast<const Internal::Scene&>(object);
}

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_SCENE_H
