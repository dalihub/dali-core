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

// CLASS HEADER
#include <dali/internal/event/actors/actor-impl.h>

// EXTERNAL INCLUDES
#include <algorithm>
#include <cmath>

// INTERNAL INCLUDES
#include <dali/public-api/common/capabilities.h>
#include <dali/public-api/common/constants.h>
#include <dali/public-api/common/dali-common.h>
#include <dali/public-api/events/hover-event.h>
#include <dali/public-api/events/touch-event.h>
#include <dali/public-api/events/wheel-event.h>
#include <dali/public-api/math/radian.h>
#include <dali/public-api/math/vector2.h>
#include <dali/public-api/math/vector3.h>

#include <dali/devel-api/actors/actor-devel.h>
#include <dali/devel-api/actors/actor-enumerations-devel.h>
#include <dali/devel-api/object/type-registry.h>

#include <dali/integration-api/debug.h>
#include <dali/integration-api/events/touch-integ.h>
#include <dali/integration-api/string-utils.h>

#include <dali/devel-api/size-negotiation/relayout-container.h>
#include <dali/internal/event/actors/actor-coords.h>
#include <dali/internal/event/actors/actor-language-table.h>
#include <dali/internal/event/actors/actor-parent.h>
#include <dali/internal/event/actors/actor-property-handler.h>
#include <dali/internal/event/common/event-thread-services.h>
#include <dali/internal/event/common/property-helper.h>
#include <dali/internal/event/common/scene-impl.h>
#include <dali/internal/event/common/thread-local-storage.h>
#include <dali/internal/event/common/type-info-impl.h>
#include <dali/internal/event/events/actor-gesture-data.h>
#include <dali/internal/event/render-tasks/render-task-impl.h>
#include <dali/internal/event/rendering/renderer-impl.h>
#include <dali/internal/update/manager/update-manager.h>
#include <dali/internal/update/nodes/node-messages.h>

using Dali::Integration::ToStdStringView;
using Dali::Internal::SceneGraph::AnimatableProperty;
using Dali::Internal::SceneGraph::Node;
using Dali::Internal::SceneGraph::PropertyBase;

#if defined(DEBUG_ENABLED)
Debug::Filter* gLogFilter = Debug::Filter::New(Debug::NoLogging, false, "LOG_DEPTH_TIMER");
#endif

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace // unnamed namespace
{
// Properties

/**
 * We want to discourage the use of property strings (minimize string comparisons),
 * particularly for the default properties.
 *              Name                  Type   writable animatable constraint-input  enum for index-checking
 */
DALI_PROPERTY_TABLE_BEGIN
DALI_PROPERTY("parentOrigin", VECTOR3, true, false, true, Dali::Actor::Property::PARENT_ORIGIN)
DALI_PROPERTY("parentOriginX", FLOAT, true, false, true, Dali::Actor::Property::PARENT_ORIGIN_X)
DALI_PROPERTY("parentOriginY", FLOAT, true, false, true, Dali::Actor::Property::PARENT_ORIGIN_Y)
DALI_PROPERTY("parentOriginZ", FLOAT, true, false, true, Dali::Actor::Property::PARENT_ORIGIN_Z)
DALI_PROPERTY("pivot", VECTOR3, true, false, true, Dali::Actor::Property::PIVOT)
DALI_PROPERTY("pivotX", FLOAT, true, false, true, Dali::Actor::Property::PIVOT_X)
DALI_PROPERTY("pivotY", FLOAT, true, false, true, Dali::Actor::Property::PIVOT_Y)
DALI_PROPERTY("pivotZ", FLOAT, true, false, true, Dali::Actor::Property::PIVOT_Z)
DALI_PROPERTY("positionUsesPivot", BOOLEAN, true, false, false, Dali::Actor::Property::POSITION_USES_PIVOT)
DALI_PROPERTY("size", VECTOR3, true, true, true, Dali::Actor::Property::SIZE)
DALI_PROPERTY("sizeWidth", FLOAT, true, true, true, Dali::Actor::Property::SIZE_WIDTH)
DALI_PROPERTY("sizeHeight", FLOAT, true, true, true, Dali::Actor::Property::SIZE_HEIGHT)
DALI_PROPERTY("sizeDepth", FLOAT, true, true, true, Dali::Actor::Property::SIZE_DEPTH)
DALI_PROPERTY("position", VECTOR3, true, true, true, Dali::Actor::Property::POSITION)
DALI_PROPERTY("positionX", FLOAT, true, true, true, Dali::Actor::Property::POSITION_X)
DALI_PROPERTY("positionY", FLOAT, true, true, true, Dali::Actor::Property::POSITION_Y)
DALI_PROPERTY("positionZ", FLOAT, true, true, true, Dali::Actor::Property::POSITION_Z)
DALI_PROPERTY("worldPosition", VECTOR3, false, false, true, Dali::Actor::Property::WORLD_POSITION)
DALI_PROPERTY("worldPositionX", FLOAT, false, false, true, Dali::Actor::Property::WORLD_POSITION_X)
DALI_PROPERTY("worldPositionY", FLOAT, false, false, true, Dali::Actor::Property::WORLD_POSITION_Y)
DALI_PROPERTY("worldPositionZ", FLOAT, false, false, true, Dali::Actor::Property::WORLD_POSITION_Z)
DALI_PROPERTY("screenPosition", VECTOR2, false, false, false, Dali::Actor::Property::SCREEN_POSITION)
DALI_PROPERTY("orientation", ROTATION, true, true, true, Dali::Actor::Property::ORIENTATION)
DALI_PROPERTY("worldOrientation", ROTATION, false, false, true, Dali::Actor::Property::WORLD_ORIENTATION)
DALI_PROPERTY("scale", VECTOR3, true, true, true, Dali::Actor::Property::SCALE)
DALI_PROPERTY("scaleX", FLOAT, true, true, true, Dali::Actor::Property::SCALE_X)
DALI_PROPERTY("scaleY", FLOAT, true, true, true, Dali::Actor::Property::SCALE_Y)
DALI_PROPERTY("scaleZ", FLOAT, true, true, true, Dali::Actor::Property::SCALE_Z)
DALI_PROPERTY("worldScale", VECTOR3, false, false, true, Dali::Actor::Property::WORLD_SCALE)
DALI_PROPERTY("inheritPosition", BOOLEAN, true, false, false, Dali::Actor::Property::INHERIT_POSITION)
DALI_PROPERTY("inheritOrientation", BOOLEAN, true, false, false, Dali::Actor::Property::INHERIT_ORIENTATION)
DALI_PROPERTY("inheritScale", BOOLEAN, true, false, false, Dali::Actor::Property::INHERIT_SCALE)
DALI_PROPERTY("visible", BOOLEAN, true, true, true, Dali::Actor::Property::VISIBLE)
DALI_PROPERTY("colorMultiplier", VECTOR4, true, true, true, Dali::Actor::Property::COLOR_MULTIPLIER)
DALI_PROPERTY("colorMultiplierRed", FLOAT, true, true, true, Dali::Actor::Property::COLOR_MULTIPLIER_RED)
DALI_PROPERTY("colorMultiplierGreen", FLOAT, true, true, true, Dali::Actor::Property::COLOR_MULTIPLIER_GREEN)
DALI_PROPERTY("colorMultiplierBlue", FLOAT, true, true, true, Dali::Actor::Property::COLOR_MULTIPLIER_BLUE)
DALI_PROPERTY("colorMultiplierAlpha", FLOAT, true, true, true, Dali::Actor::Property::COLOR_MULTIPLIER_ALPHA)
DALI_PROPERTY("opacity", FLOAT, true, true, true, Dali::Actor::Property::OPACITY)
DALI_PROPERTY("worldColorMultiplier", VECTOR4, false, false, true, Dali::Actor::Property::WORLD_COLOR_MULTIPLIER)
DALI_PROPERTY("colorMode", INTEGER, true, false, false, Dali::Actor::Property::COLOR_MODE)
DALI_PROPERTY("worldMatrix", MATRIX, false, false, true, Dali::Actor::Property::WORLD_MATRIX)
DALI_PROPERTY("drawMode", INTEGER, true, false, false, Dali::Actor::Property::DRAW_MODE)
DALI_PROPERTY("depthIndex", INTEGER, true, false, false, Dali::Actor::Property::DEPTH_INDEX)
DALI_PROPERTY("blendEquation", INTEGER, true, false, false, Dali::Actor::Property::BLEND_EQUATION)
DALI_PROPERTY("clippingMode", STRING, true, false, false, Dali::Actor::Property::CLIPPING_MODE)
DALI_PROPERTY("name", STRING, true, false, false, Dali::Actor::Property::NAME)
DALI_PROPERTY("sensitive", BOOLEAN, true, false, false, Dali::Actor::Property::SENSITIVE)
DALI_PROPERTY("leaveRequired", BOOLEAN, true, false, false, Dali::Actor::Property::LEAVE_REQUIRED)
DALI_PROPERTY("touchHitAreaMargin", INSETS, true, false, false, Dali::Actor::Property::TOUCH_HIT_AREA_MARGIN)
DALI_PROPERTY("allowSelfInitiatedTouchOnly", BOOLEAN, true, false, false, Dali::Actor::Property::ALLOW_SELF_INITIATED_TOUCH_ONLY)
DALI_PROPERTY("dispatchTouchMotion", BOOLEAN, true, false, false, Dali::Actor::Property::DISPATCH_TOUCH_MOTION)
DALI_PROPERTY("dispatchHoverMotion", BOOLEAN, true, false, false, Dali::Actor::Property::DISPATCH_HOVER_MOTION)
DALI_PROPERTY("focusable", BOOLEAN, true, false, false, Dali::Actor::Property::FOCUSABLE)
DALI_PROPERTY("focusOnTouch", BOOLEAN, true, false, false, Dali::Actor::Property::FOCUS_ON_TOUCH)
DALI_PROPERTY("allowDescendantFocus", BOOLEAN, true, false, false, Dali::Actor::Property::ALLOW_DESCENDANT_FOCUS)
DALI_PROPERTY("enabled", BOOLEAN, true, false, false, Dali::Actor::Property::ENABLED)
DALI_PROPERTY("layoutDirection", STRING, true, false, false, Dali::Actor::Property::LAYOUT_DIRECTION)
DALI_PROPERTY("culled", BOOLEAN, false, false, true, Dali::Actor::Property::CULLED)
DALI_PROPERTY("ignored", BOOLEAN, true, false, true, Dali::Actor::Property::IGNORED)
DALI_PROPERTY("worldIgnored", BOOLEAN, false, false, true, Dali::Actor::Property::WORLD_IGNORED)
DALI_PROPERTY("id", INTEGER, false, false, false, Dali::Actor::Property::ID)
DALI_PROPERTY("hierarchyDepth", INTEGER, false, false, false, Dali::Actor::Property::HIERARCHY_DEPTH)
DALI_PROPERTY("isRoot", BOOLEAN, false, false, false, Dali::Actor::Property::IS_ROOT)
DALI_PROPERTY("isLayer", BOOLEAN, false, false, false, Dali::Actor::Property::IS_LAYER)
DALI_PROPERTY("connectedToScene", BOOLEAN, false, false, false, Dali::Actor::Property::CONNECTED_TO_SCENE)
DALI_PROPERTY("updateAreaHint", VECTOR4, true, false, false, Dali::Actor::Property::UPDATE_AREA_HINT)
DALI_PROPERTY("siblingOrder", INTEGER, true, false, false, Dali::DevelActor::Property::SIBLING_ORDER)
DALI_PROPERTY("captureAllTouchAfterStart", BOOLEAN, true, false, false, Dali::DevelActor::Property::CAPTURE_ALL_TOUCH_AFTER_START)
DALI_PROPERTY("useTextureUpdateArea", BOOLEAN, true, false, false, Dali::DevelActor::Property::USE_TEXTURE_UPDATE_AREA)
DALI_PROPERTY("childrenDepthIndexPolicy", INTEGER, true, false, false, Dali::DevelActor::Property::CHILDREN_DEPTH_INDEX_POLICY)
DALI_PROPERTY("sizeModeFactor", VECTOR3, true, false, false, Dali::DevelActor::Property::SIZE_MODE_FACTOR)
DALI_PROPERTY("widthResizePolicy", STRING, true, false, false, Dali::DevelActor::Property::WIDTH_RESIZE_POLICY)
DALI_PROPERTY("heightResizePolicy", STRING, true, false, false, Dali::DevelActor::Property::HEIGHT_RESIZE_POLICY)
DALI_PROPERTY("sizeScalePolicy", INTEGER, true, false, false, Dali::DevelActor::Property::SIZE_SCALE_POLICY)
DALI_PROPERTY("widthForHeight", BOOLEAN, true, false, false, Dali::DevelActor::Property::WIDTH_FOR_HEIGHT)
DALI_PROPERTY("heightForWidth", BOOLEAN, true, false, false, Dali::DevelActor::Property::HEIGHT_FOR_WIDTH)
DALI_PROPERTY("padding", VECTOR4, true, false, false, Dali::DevelActor::Property::PADDING)
DALI_PROPERTY("minimumSize", VECTOR2, true, false, false, Dali::DevelActor::Property::MINIMUM_SIZE)
DALI_PROPERTY("maximumSize", VECTOR2, true, false, false, Dali::DevelActor::Property::MAXIMUM_SIZE)
DALI_PROPERTY("layoutDirectionLegacy", STRING, true, false, false, Dali::DevelActor::Property::LAYOUT_DIRECTION_LEGACY)
DALI_PROPERTY("inheritLayoutDirectionLegacy", BOOLEAN, true, false, false, Dali::DevelActor::Property::INHERIT_LAYOUT_DIRECTION_LEGACY)
DALI_PROPERTY_TABLE_END(DEFAULT_ACTOR_PROPERTY_START_INDEX, ActorDefaultProperties)

// Signals

static constexpr std::string_view SIGNAL_TOUCH_EVENT                  = "touchEvent";
static constexpr std::string_view SIGNAL_HOVER_EVENT                  = "hoverEvent";
static constexpr std::string_view SIGNAL_WHEEL_EVENT                  = "wheelEvent";
static constexpr std::string_view SIGNAL_SCENE_CONNECTED              = "sceneConnected";
static constexpr std::string_view SIGNAL_SCENE_DISCONNECTED           = "sceneDisconnected";
static constexpr std::string_view SIGNAL_ON_RELAYOUT                  = "onRelayout";
static constexpr std::string_view SIGNAL_INTERCEPT_TOUCH_EVENT        = "interceptTouchEvent";
static constexpr std::string_view SIGNAL_INTERCEPT_WHEEL_EVENT        = "interceptWheelEvent";
static constexpr std::string_view SIGNAL_VISIBILITY_CHANGED           = "visibilityChanged";
static constexpr std::string_view SIGNAL_EFFECTIVE_VISIBILITY_CHANGED = "effectiveVisibilityChanged";
static constexpr std::string_view SIGNAL_ON_SCENE_VISIBILITY_CHANGED  = "onSceneVisibilityChanged";
static constexpr std::string_view SIGNAL_LAYOUT_DIRECTION_CHANGED     = "layoutDirectionChanged";
static constexpr std::string_view SIGNAL_LANGUAGE_CHANGED             = "languageChanged";
static constexpr std::string_view SIGNAL_CHILD_ADDED                  = "childAdded";
static constexpr std::string_view SIGNAL_CHILD_REMOVED                = "childRemoved";

// Actions

static constexpr std::string_view ACTION_SHOW = "show";
static constexpr std::string_view ACTION_HIDE = "hide";

BaseHandle CreateActor()
{
  return Dali::Actor::New();
}

/**
 * Connects a callback function with the object's signals.
 * @param[in] object The object providing the signal.
 * @param[in] tracker Used to disconnect the signal.
 * @param[in] signalName The signal to connect to.
 * @param[in] functor A newly allocated FunctorDelegate.
 * @return True if the signal was connected.
 * @post If a signal was connected, ownership of functor was passed to CallbackBase. Otherwise the caller is responsible for deleting the unused functor.
 */
static bool DoConnectSignal(BaseObject*                 object,
                            ConnectionTrackerInterface* tracker,
                            const Dali::String&         signalName,
                            FunctorDelegate*            functor)
{
  bool   connected(true);
  Actor* actor = static_cast<Actor*>(object); // TypeRegistry guarantees that this is the correct type.

  std::string_view name = ToStdStringView(signalName);

  if(name == SIGNAL_TOUCH_EVENT)
  {
    actor->TouchEventSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_HOVER_EVENT)
  {
    actor->HoverEventSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_WHEEL_EVENT)
  {
    actor->WheelEventSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_INTERCEPT_TOUCH_EVENT)
  {
    actor->InterceptTouchEventSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_INTERCEPT_WHEEL_EVENT)
  {
    actor->InterceptWheelEventSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_SCENE_CONNECTED)
  {
    actor->SceneConnectedSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_SCENE_DISCONNECTED)
  {
    actor->SceneDisconnectedSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_ON_RELAYOUT)
  {
    actor->OnRelayoutSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_VISIBILITY_CHANGED)
  {
    actor->VisibilityChangedSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_EFFECTIVE_VISIBILITY_CHANGED)
  {
    actor->EffectiveVisibilityChangedSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_ON_SCENE_VISIBILITY_CHANGED)
  {
    actor->OnSceneVisibilityChangedSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_LAYOUT_DIRECTION_CHANGED)
  {
    actor->LayoutDirectionChangedSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_LANGUAGE_CHANGED)
  {
    actor->LanguageChangedSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_CHILD_ADDED)
  {
    actor->ChildAddedSignal().Connect(tracker, functor);
  }
  else if(name == SIGNAL_CHILD_REMOVED)
  {
    actor->ChildRemovedSignal().Connect(tracker, functor);
  }
  else
  {
    // signalName does not match any signal
    connected = false;
  }

  return connected;
}

/**
 * Performs actions as requested using the action name.
 * @param[in] object The object on which to perform the action.
 * @param[in] actionName The action to perform.
 * @param[in] attributes The attributes with which to perfrom this action.
 * @return true if the action was done.
 */
bool DoAction(BaseObject*          object,
              const Dali::String&  actionName,
              const Property::Map& attributes)
{
  bool   done  = false;
  Actor* actor = dynamic_cast<Actor*>(object);

  if(actor)
  {
    std::string_view name = ToStdStringView(actionName);
    if(name == ACTION_SHOW)
    {
      actor->SetVisible(true);
      done = true;
    }
    else if(name == ACTION_HIDE)
    {
      actor->SetVisible(false);
      done = true;
    }
  }

  return done;
}

TypeRegistration mType(typeid(Dali::Actor), typeid(Dali::Handle), CreateActor, ActorDefaultProperties);

SignalConnectorType signalConnector2(mType, SIGNAL_TOUCH_EVENT.data(), &DoConnectSignal);
SignalConnectorType signalConnector3(mType, SIGNAL_HOVER_EVENT.data(), &DoConnectSignal);
SignalConnectorType signalConnector4(mType, SIGNAL_WHEEL_EVENT.data(), &DoConnectSignal);
SignalConnectorType signalConnector5(mType, SIGNAL_INTERCEPT_TOUCH_EVENT.data(), &DoConnectSignal);
SignalConnectorType signalConnector6(mType, SIGNAL_INTERCEPT_WHEEL_EVENT.data(), &DoConnectSignal);
SignalConnectorType signalConnector7(mType, SIGNAL_SCENE_CONNECTED.data(), &DoConnectSignal);
SignalConnectorType signalConnector8(mType, SIGNAL_SCENE_DISCONNECTED.data(), &DoConnectSignal);
SignalConnectorType signalConnector9(mType, SIGNAL_CHILD_ADDED.data(), &DoConnectSignal);
SignalConnectorType signalConnector10(mType, SIGNAL_CHILD_REMOVED.data(), &DoConnectSignal);
SignalConnectorType signalConnector11(mType, SIGNAL_VISIBILITY_CHANGED.data(), &DoConnectSignal);
SignalConnectorType signalConnector12(mType, SIGNAL_EFFECTIVE_VISIBILITY_CHANGED.data(), &DoConnectSignal);
SignalConnectorType signalConnector13(mType, SIGNAL_LAYOUT_DIRECTION_CHANGED.data(), &DoConnectSignal);
SignalConnectorType signalConnector14(mType, SIGNAL_ON_RELAYOUT.data(), &DoConnectSignal);
SignalConnectorType signalConnector15(mType, SIGNAL_ON_SCENE_VISIBILITY_CHANGED.data(), &DoConnectSignal);
SignalConnectorType signalConnector16(mType, SIGNAL_LANGUAGE_CHANGED.data(), &DoConnectSignal);

TypeAction a1(mType, ACTION_SHOW.data(), &DoAction);
TypeAction a2(mType, ACTION_HIDE.data(), &DoAction);

/// Helper for emitting a signal
template<typename Signal, typename Event>
bool EmitConsumingSignal(Actor& actor, Signal& signal, const Event& event)
{
  bool consumed = false;

  if(!signal.Empty())
  {
    Dali::Actor handle(&actor);
    consumed = signal.Emit(handle, event);
  }
  return consumed;
}

/// Helper for emitting a signal
/// If any one of the multiple callbacks returns true, the entire callback is consumed.
template<typename Signal, typename Event>
bool EmitConsumingSignalOr(Actor& actor, Signal& signal, const Event& event)
{
  bool consumed = false;

  if(!signal.Empty())
  {
    Dali::Actor handle(&actor);
    consumed = signal.EmitOr(handle, event);
  }
  return consumed;
}

/// Helper for emitting signals with multiple parameters
template<typename Signal, typename... Param>
void EmitSignal(Actor& actor, Signal& signal, Param... params)
{
  if(!signal.Empty())
  {
    Dali::Actor handle(&actor);
    signal.Emit(handle, params...);
  }
}

using ActorParentSiblingOrderMethod           = void (ActorParent::*)(Actor&);
using ActorParentSiblingOrderMethodWithTarget = void (ActorParent::*)(Actor&, Actor&);

/// Helper to check and call actor sibling methods in ActorParent
void CheckParentAndCall(ActorParent* parent, Actor& actor, ActorParentSiblingOrderMethod memberFunction)
{
  if(parent)
  {
    (parent->*memberFunction)(actor);
  }
  else
  {
    DALI_LOG_WARNING("Actor must have a parent, Sibling order not changed.\n");
  }
}

/// Helper to check and call actor sibling methods with a target parameter in ActorParent
void CheckParentAndCall(ActorParent* parent, Actor& actor, Actor& target, ActorParentSiblingOrderMethodWithTarget memberFunction)
{
  if(parent)
  {
    (parent->*memberFunction)(actor, target);
  }
  else
  {
    DALI_LOG_WARNING("Actor must have a parent, Sibling order not changed.\n");
  }
}

/**
 * @brief Get the stack of visibility changed actors.
 * @return The global visibility changed actors stack.
 */
ActorContainer& GetVisibilityChangedActorStack()
{
  static ActorContainer gVisibilityChangedActorStack; ///< Stack of visibility changed actors. Latest actor is the latest visibility changed actor.
  return gVisibilityChangedActorStack;
}

constexpr uint8_t EMPTY_OFF_SCREEN_RENDERABLE_BIT_FIELD     = 0x00;
constexpr uint8_t OFF_SCREEN_RENDERABLE_TYPE_FORWARD_MASK   = 0x0f;
constexpr uint8_t OFF_SCREEN_RENDERABLE_TYPE_FORWARD_VALUE  = 0x01;
constexpr uint8_t OFF_SCREEN_RENDERABLE_TYPE_BACKWARD_MASK  = 0xf0;
constexpr uint8_t OFF_SCREEN_RENDERABLE_TYPE_BACKWARD_VALUE = 0x10;

} // unnamed namespace

ActorPtr Actor::New()
{
  // pass a reference to actor, actor does not own its node
  ActorPtr actor(new Actor(BASIC, *CreateNode()));

  // Second-phase construction
  actor->Initialize();

  return actor;
}

const SceneGraph::Node* Actor::CreateNode()
{
  // create node. Nodes are owned by the update manager
  SceneGraph::Node*              node = SceneGraph::Node::New();
  OwnerPointer<SceneGraph::Node> transferOwnership(node);
  Internal::ThreadLocalStorage*  tls = Internal::ThreadLocalStorage::GetInternal();

  DALI_ASSERT_ALWAYS(tls && "ThreadLocalStorage is null");

  AddNodeMessage(tls->GetUpdateManager(), transferOwnership);

  return node;
}

void Actor::SetName(std::string_view name)
{
  mName = name;

  // ATTENTION: string for debug purposes is not thread safe.
  DALI_LOG_SET_OBJECT_STRING(const_cast<SceneGraph::Node*>(&GetNode()), mName.c_str());
}

void Actor::SetAnnotation(Dali::StringView annotationId, Dali::StringView annotationType, Dali::StringView annotationInfo)
{
  if(!mAnnotation)
  {
    mAnnotation = std::make_unique<Annotation>();
  }

  mAnnotation->annotationId   = annotationId;
  mAnnotation->annotationType = annotationType;
  mAnnotation->annotationInfo = annotationInfo;
}

bool Actor::GetAnnotation(Dali::String& annotationId, Dali::String& annotationType, Dali::String& annotationInfo) const
{
  if(!mAnnotation)
  {
    return false;
  }

  annotationId   = mAnnotation->annotationId;
  annotationType = mAnnotation->annotationType;
  annotationInfo = mAnnotation->annotationInfo;
  return true;
}

void Actor::ClearAnnotation()
{
  mAnnotation.reset();
}

uint32_t Actor::GetId() const
{
  return GetNode().GetId();
}

Dali::Layer Actor::GetLayer()
{
  Dali::Layer layer;

  // Short-circuit for Layer derived actors
  if(mIsLayer)
  {
    layer = Dali::Layer(static_cast<Dali::Internal::Layer*>(this)); // static cast as we trust the flag
  }

  // Find the immediate Layer parent
  for(Actor* parent = GetParent(); !layer && parent != nullptr; parent = parent->GetParent())
  {
    if(parent->IsLayer())
    {
      layer = Dali::Layer(static_cast<Dali::Internal::Layer*>(parent)); // static cast as we trust the flag
    }
  }

  return layer;
}

void Actor::Unparent()
{
  if(mParent)
  {
    // Remove this actor from the parent. The remove will put a relayout request in for
    // the parent if required
    mParent->Remove(*this);
    // mParent is now NULL!
  }
}

void Actor::SetParentOrigin(const Vector3& origin)
{
  // node is being used in a separate thread; queue a message to set the value & base value
  SetParentOriginMessage(GetEventThreadServices(), GetNode(), origin);

  // Cache for event-thread access
  if(!mParentOrigin)
  {
    // not allocated, check if different from default
    if(ParentOrigin::DEFAULT != origin)
    {
      mParentOrigin = new Vector3(origin);
    }
  }
  else
  {
    // check if different from current costs more than just set
    *mParentOrigin = origin;
  }
}

const Vector3& Actor::GetParentOrigin() const
{
  // Cached for event-thread access
  if(mParentOrigin)
  {
    return *mParentOrigin;
  }
  return ParentOrigin::DEFAULT;
}

float Actor::GetParentOriginX() const
{
  return GetParentOrigin().x;
}

float Actor::GetParentOriginY() const
{
  return GetParentOrigin().y;
}

float Actor::GetParentOriginZ() const
{
  return GetParentOrigin().z;
}

void Actor::SetPivot(const Vector3& anchor)
{
  // node is being used in a separate thread; queue a message to set the value & base value
  SetPivotMessage(GetEventThreadServices(), GetNode(), anchor);

  // Cache for event-thread access
  if(!mPivot)
  {
    // not allocated, check if different from default
    if(Pivot::DEFAULT != anchor)
    {
      mPivot = new Vector3(anchor);
    }
  }
  else
  {
    // check if different from current costs more than just set
    *mPivot = anchor;
  }
}

const Vector3& Actor::GetPivot() const
{
  // Cached for event-thread access
  if(mPivot)
  {
    return *mPivot;
  }
  return Pivot::DEFAULT;
}

float Actor::GetPivotX() const
{
  return GetPivot().x;
}

float Actor::GetPivotY() const
{
  return GetPivot().y;
}

float Actor::GetPivotZ() const
{
  return GetPivot().z;
}

void Actor::SetPosition(const Vector3& position)
{
  mTargetPosition = position;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformPropertyMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mPosition, &SceneGraph::TransformManagerPropertyHandler<Vector3>::Bake, position);
}

void Actor::SetX(float x)
{
  mTargetPosition.x = x;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformComponentMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mPosition, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeX, x);
}

void Actor::SetY(float y)
{
  mTargetPosition.y = y;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformComponentMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mPosition, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeY, y);
}

void Actor::SetZ(float z)
{
  mTargetPosition.z = z;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformComponentMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mPosition, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeZ, z);
}

void Actor::TranslateBy(const Vector3& distance)
{
  mTargetPosition += distance;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformPropertyMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mPosition, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeRelative, distance);
}

float Actor::GetX() const
{
  return mTargetPosition.x;
}

float Actor::GetY() const
{
  return mTargetPosition.y;
}

float Actor::GetZ() const
{
  return mTargetPosition.z;
}

const Vector3& Actor::GetPosition() const
{
  return mTargetPosition;
}

const Vector3& Actor::GetCurrentPosition() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetPosition();
}

const Vector3& Actor::GetWorldPosition() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetWorldPosition();
}

float Actor::GetWorldPositionX() const
{
  return GetWorldPosition().x;
}

float Actor::GetWorldPositionY() const
{
  return GetWorldPosition().y;
}

float Actor::GetWorldPositionZ() const
{
  return GetWorldPosition().z;
}

Vector2 Actor::GetScreenPosition() const
{
  if(mScene)
  {
    if(mLayer3DParentsCount == 0)
    {
      // We can assume that this actor is under 2d layer. Use faster, but imprecise algorithm
      return CalculateCurrentActorScreenPosition(*this);
    }
    else
    {
      return CalculateCurrentActorScreenPositionRenderTaskList(*this);
    }
  }
  return Vector2::ZERO;
}

Vector2 Actor::CalculateScreenPosition() const
{
  if(mScene)
  {
    if(mLayer3DParentsCount == 0)
    {
      // We can assume that this actor is under 2d layer. Use faster, but imprecise algorithm
      return CalculateActorScreenPosition(*this);
    }
    else
    {
      return CalculateActorScreenPositionRenderTaskList(*this);
    }
  }
  return Vector2::ZERO;
}

void Actor::SetInheritPosition(bool inherit)
{
  if(mInheritPosition != inherit)
  {
    // non animatable so keep local copy
    mInheritPosition = inherit;
    SetInheritPositionMessage(GetEventThreadServices(), GetNode(), inherit);
  }
}

void Actor::SetOrientation(const Radian& angle, const Vector3& axis)
{
  Vector3 normalizedAxis(axis.x, axis.y, axis.z);
  normalizedAxis.Normalize();

  Quaternion orientation(angle, normalizedAxis);

  SetOrientation(orientation);
}

void Actor::SetOrientation(const Quaternion& orientation)
{
  mTargetOrientation = orientation;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformPropertyMessage<Quaternion>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mOrientation, &SceneGraph::TransformManagerPropertyHandler<Quaternion>::Bake, orientation);
}

void Actor::RotateBy(const Radian& angle, const Vector3& axis)
{
  RotateBy(Quaternion(angle, axis));
}

void Actor::RotateBy(const Quaternion& relativeRotation)
{
  mTargetOrientation *= Quaternion(relativeRotation);

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformPropertyMessage<Quaternion>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mOrientation, &SceneGraph::TransformManagerPropertyHandler<Quaternion>::BakeRelative, relativeRotation);
}

const Quaternion& Actor::GetOrientation() const
{
  return mTargetOrientation;
}

const Quaternion& Actor::GetCurrentOrientation() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetOrientation();
}

const Quaternion& Actor::GetWorldOrientation() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetWorldOrientation();
}

void Actor::SetInheritOrientation(bool inherit)
{
  if(mInheritOrientation != inherit)
  {
    // non animatable so keep local copy
    mInheritOrientation = inherit;
    // node is being used in a separate thread; queue a message to set the value
    SetInheritOrientationMessage(GetEventThreadServices(), GetNode(), inherit);
  }
}

void Actor::SetScale(const Vector3& scale)
{
  mTargetScale = scale;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformPropertyMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mScale, &SceneGraph::TransformManagerPropertyHandler<Vector3>::Bake, scale);
}

void Actor::SetScaleX(float x)
{
  mTargetScale.x = x;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformComponentMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mScale, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeX, x);
}

void Actor::SetScaleY(float y)
{
  mTargetScale.y = y;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformComponentMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mScale, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeY, y);
}

void Actor::SetScaleZ(float z)
{
  mTargetScale.z = z;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformComponentMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mScale, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeZ, z);
}

void Actor::ScaleBy(const Vector3& relativeScale)
{
  mTargetScale *= relativeScale;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformPropertyMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mScale, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeRelativeMultiply, relativeScale);
}

const Vector3& Actor::GetScale() const
{
  return mTargetScale;
}

float Actor::GetScaleX() const
{
  return GetScale().x;
}

float Actor::GetScaleY() const
{
  return GetScale().y;
}

float Actor::GetScaleZ() const
{
  return GetScale().z;
}

const Vector3& Actor::GetCurrentScale() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetScale();
}

const Vector3& Actor::GetCurrentWorldScale() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetWorldScale();
}

const Vector3& Actor::GetWorldScale() const
{
  return GetCurrentWorldScale();
}

void Actor::SetInheritScale(bool inherit)
{
  if(mInheritScale != inherit)
  {
    // non animatable so keep local copy
    mInheritScale = inherit;
    // node is being used in a separate thread; queue a message to set the value
    SetInheritScaleMessage(GetEventThreadServices(), GetNode(), inherit);
  }
}

ActorPtr Actor::GetVisiblityChangedActor()
{
  if(!GetVisibilityChangedActorStack().empty())
  {
    return GetVisibilityChangedActorStack().back();
  }
  return ActorPtr();
}

void Actor::SetVisible(bool visible)
{
  SetVisibleInternal(visible, SendMessage::TRUE);
}

bool Actor::IsVisible() const
{
  return mVisible;
}

bool Actor::IsOnSceneVisible() const
{
  return CalculateActorOnSceneVisible(*this);
}

void Actor::SetOpacity(float opacity)
{
  mTargetColor.a = opacity;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodePropertyComponentMessage<Vector4>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mColorMultiplier, &AnimatableProperty<Vector4>::BakeW, opacity);

  RequestRenderingMessage(GetEventThreadServices().GetUpdateManager());
}

float Actor::GetOpacity() const
{
  return mTargetColor.a;
}

float Actor::GetCurrentOpacity() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetOpacity();
}

void Actor::SetColorMultiplier(const Vector4& color)
{
  mTargetColor = color;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodePropertyMessage<Vector4>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mColorMultiplier, &AnimatableProperty<Vector4>::Bake, color);

  RequestRenderingMessage(GetEventThreadServices().GetUpdateManager());
}

void Actor::SetColorMultiplierRed(float red)
{
  mTargetColor.r = red;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodePropertyComponentMessage<Vector4>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mColorMultiplier, &AnimatableProperty<Vector4>::BakeX, red);

  RequestRenderingMessage(GetEventThreadServices().GetUpdateManager());
}

void Actor::SetColorMultiplierGreen(float green)
{
  mTargetColor.g = green;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodePropertyComponentMessage<Vector4>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mColorMultiplier, &AnimatableProperty<Vector4>::BakeY, green);

  RequestRenderingMessage(GetEventThreadServices().GetUpdateManager());
}

void Actor::SetColorMultiplierBlue(float blue)
{
  mTargetColor.b = blue;

  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodePropertyComponentMessage<Vector4>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mColorMultiplier, &AnimatableProperty<Vector4>::BakeZ, blue);

  RequestRenderingMessage(GetEventThreadServices().GetUpdateManager());
}

const Vector4& Actor::GetColorMultiplier() const
{
  return mTargetColor;
}

float Actor::GetColorMultiplierRed() const
{
  return mTargetColor.r;
}

float Actor::GetColorMultiplierGreen() const
{
  return mTargetColor.g;
}

float Actor::GetColorMultiplierBlue() const
{
  return mTargetColor.b;
}

float Actor::GetColorMultiplierAlpha() const
{
  return mTargetColor.a;
}

const Vector4& Actor::GetCurrentColorMultiplier() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetColorMultiplier();
}

const Vector4& Actor::GetWorldColorMultiplier() const
{
  return GetNode().GetWorldColorMultiplier();
}

void Actor::SetChildrenDepthIndexPolicy(DevelActor::ChildrenDepthIndexPolicy::Type childrenDepthIndexPolicy)
{
  mChildrenDepthIndexPolicy = childrenDepthIndexPolicy;
  RequestRenderTaskReorder();
  if(mScene)
  {
    mScene->RequestRebuildDepthTree();
  }
}

void Actor::SetDepthIndex(int32_t depthIndex)
{
  if(mDepthIndex == depthIndex)
  {
    return;
  }

  // Keep the parent's non-zero depth-index child counter up to date so that the
  // depth-tree build and hit-test can take a fast path when no override is set.
  if(Actor* parent = GetParent())
  {
    parent->mParentImpl.NotifyChildDepthIndexChanged(mDepthIndex, depthIndex);
  }
  mDepthIndex = depthIndex;

  // Draw order changed: rebuild the depth tree. Note we do NOT touch mChildren,
  // so sibling order / GetChildAt() are unaffected.
  RequestRenderTaskReorder();
  if(mScene)
  {
    mScene->RequestRebuildDepthTree();
  }
}

void Actor::SetSizeModeFactor(const Vector3& factor)
{
  mSizer.SetSizeModeFactor(factor);
}

const Vector3& Actor::GetSizeModeFactor() const
{
  return mSizer.GetSizeModeFactor();
}

void Actor::SetColorMode(ColorMode colorMode)
{
  // non animatable so keep local copy
  mColorMode = colorMode;
  // node is being used in a separate thread; queue a message to set the value
  SetColorModeMessage(GetEventThreadServices(), GetNode(), colorMode);
}

void Actor::SetSize(float width, float height)
{
  SetSize(Vector2(width, height));
}

void Actor::SetSize(float width, float height, float depth)
{
  SetSize(Vector3(width, height, depth));
}

void Actor::SetSize(const Vector2& size)
{
  SetSize(Vector3(size.width, size.height, 0.f));
}

void Actor::SetSize(const Vector3& size)
{
  mSizer.SetSize(size);
}

Vector3 Actor::GetSize() const
{
  return GetTargetSize();
}

void Actor::SetWidth(float width)
{
  mSizer.SetWidth(width);
}

float Actor::GetWidth() const
{
  return GetTargetSize().width;
}

void Actor::SetHeight(float height)
{
  mSizer.SetHeight(height);
}

float Actor::GetHeight() const
{
  return GetTargetSize().height;
}

void Actor::SetDepth(float depth)
{
  mSizer.SetDepth(depth);
  // node is being used in a separate thread; queue a message to set the value & base value
  SceneGraph::NodeTransformComponentMessage<Vector3>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mSize, &SceneGraph::TransformManagerPropertyHandler<Vector3>::BakeZ, depth);
}

float Actor::GetDepth() const
{
  return GetTargetSize().depth;
}

Vector3 Actor::GetTargetSize() const
{
  return mSizer.GetTargetSize();
}

const Vector3& Actor::GetCurrentSize() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().GetSize();
}

Vector3 Actor::GetNaturalSize() const
{
  // It is up to deriving classes to return the appropriate natural size
  return Vector3(0.0f, 0.0f, 0.0f);
}

void Actor::SetResizePolicy(ResizePolicy::Type policy, Dimension::Type dimension)
{
  mSizer.SetResizePolicy(policy, dimension);
}

ResizePolicy::Type Actor::GetResizePolicy(Dimension::Type dimension) const
{
  return mSizer.GetResizePolicy(dimension);
}

void Actor::SetRelayoutEnabled(bool relayoutEnabled)
{
  mSizer.SetRelayoutEnabled(relayoutEnabled);
}

bool Actor::IsRelayoutEnabled() const
{
  return mSizer.IsRelayoutEnabled();
}

void Actor::SetLayoutDirty(bool dirty, Dimension::Type dimension)
{
  mSizer.SetLayoutDirty(dirty, dimension);
}

bool Actor::IsLayoutDirty(Dimension::Type dimension) const
{
  return mSizer.IsLayoutDirty(dimension);
}

bool Actor::IsRelayoutPossible(Dimension::Type dimension) const
{
  return mSizer.IsRelayoutPossible(dimension);
}

bool Actor::RelayoutRequired(Dimension::Type dimension) const
{
  return mSizer.RelayoutRequired(dimension);
}

uint32_t Actor::AddRenderer(Renderer& renderer)
{
  if(!mRenderers)
  {
    mRenderers = new RendererContainer(GetEventThreadServices(), false);
  }
  return mRenderers->Add(*this, renderer, mIsBlendEquationSet, mBlendEquation);
}

uint32_t Actor::GetRendererCount() const
{
  return mRenderers ? mRenderers->GetCount() : 0u;
}

RendererPtr Actor::GetRendererAt(uint32_t index)
{
  return mRenderers ? mRenderers->GetRendererAt(index) : nullptr;
}

void Actor::RemoveRenderer(Renderer& renderer)
{
  if(mRenderers)
  {
    mRenderers->Remove(*this, renderer);
  }
}

void Actor::RemoveRenderer(uint32_t index)
{
  if(mRenderers)
  {
    mRenderers->Remove(*this, index);
  }
}

void Actor::SetBlendEquation(Dali::BlendEquation::Type blendEquation)
{
  if(Dali::Capabilities::IsBlendEquationSupported(blendEquation))
  {
    if(mBlendEquation != blendEquation)
    {
      mBlendEquation = blendEquation;
      if(mRenderers)
      {
        mRenderers->SetBlending(blendEquation);
      }
      if(mCacheRenderers)
      {
        mCacheRenderers->SetBlending(blendEquation);
      }
    }
    mIsBlendEquationSet = true;
  }
  else
  {
    DALI_LOG_ERROR("Invalid blend equation is entered.\n");
  }
}

Dali::BlendEquation::Type Actor::GetBlendEquation() const
{
  return mBlendEquation;
}

void Actor::SetTransparent(bool transparent)
{
  SetTransparentMessage(GetEventThreadServices(), GetNode(), transparent);
}

bool Actor::IsTransparent() const
{
  return GetNode().IsTransparent();
}

const Matrix& Actor::GetWorldMatrix() const
{
  return GetNode().GetWorldMatrix();
}

bool Actor::IsCulled() const
{
  // node is being used in a separate thread; copy the value from the previous update
  return GetNode().IsCulled();
}

void Actor::SetDrawMode(DrawMode::Type drawMode)
{
  if(mDrawMode == drawMode)
  {
    return;
  }

  // this flag is not animatable so keep the value
  mDrawMode = drawMode;

  if(mScene)
  {
    if(IsOverlay())
    {
      mScene->SetOverlayContent();
    }
    else
    {
      mScene->RemoveOverlayContent();
    }
  }

  // node is being used in a separate thread; queue a message to set the value
  SetDrawModeMessage(GetEventThreadServices(), GetNode(), drawMode);
}

bool Actor::ScreenToLocal(float& localX, float& localY, float screenX, float screenY) const
{
  return mScene && OnScene() && ConvertScreenToLocalRenderTaskList(mScene->GetRenderTaskList(), GetNode().GetWorldMatrix(), GetCurrentSize(), localX, localY, screenX, screenY);
}

bool Actor::ScreenToLocal(const RenderTask& renderTask, float& localX, float& localY, float screenX, float screenY) const
{
  return OnScene() && ConvertScreenToLocalRenderTask(renderTask, GetNode().GetWorldMatrix(), GetCurrentSize(), localX, localY, screenX, screenY);
}

bool Actor::ScreenToLocal(const Matrix& viewMatrix, const Matrix& projectionMatrix, const BoundsInteger& viewport, float& localX, float& localY, float screenX, float screenY) const
{
  return OnScene() && ConvertScreenToLocal(viewMatrix, projectionMatrix, GetNode().GetWorldMatrix(), GetCurrentSize(), viewport, localX, localY, screenX, screenY);
}

ActorGestureData& Actor::GetGestureData()
{
  // Likely scenario is that once gesture-data is created for this actor, the actor will require
  // that gesture for its entire life-time so no need to destroy it until the actor is destroyed
  if(nullptr == mGestureData)
  {
    mGestureData = new ActorGestureData;
  }
  return *mGestureData;
}

bool Actor::IsGestureRequired(GestureType::Value type) const
{
  return mGestureData && mGestureData->IsGestureRequired(type);
}

bool Actor::EmitInterceptTouchEventSignal(const Dali::TouchEvent& touch)
{
  if(mScene && mScene->IsGeometryHittestEnabled())
  {
    return EmitConsumingSignalOr(*this, mInterceptTouchEventSignal, touch);
  }
  return EmitConsumingSignal(*this, mInterceptTouchEventSignal, touch);
}

bool Actor::DispatchTouchEvent(const Dali::TouchEvent& touch)
{
  bool consumed = OnTouchEvent(touch);
  consumed      = EmitTouchEventSignal(touch) || consumed;
  OnFinalizeTouchEventDispatch(touch);
  return consumed;
}

bool Actor::EmitTouchEventSignal(const Dali::TouchEvent& touch)
{
  if(mScene && mScene->IsGeometryHittestEnabled())
  {
    return EmitConsumingSignalOr(*this, mTouchEventSignal, touch);
  }
  return EmitConsumingSignal(*this, mTouchEventSignal, touch);
}

bool Actor::DispatchHoverEvent(const Dali::HoverEvent& event)
{
  bool consumed = OnHoverEvent(event);
  consumed      = EmitHoverEventSignal(event) || consumed;
  OnFinalizeHoverEventDispatch(event);
  return consumed;
}

bool Actor::EmitHoverEventSignal(const Dali::HoverEvent& event)
{
  if(mScene && mScene->IsGeometryHittestEnabled())
  {
    return EmitConsumingSignalOr(*this, mHoverEventSignal, event);
  }
  return EmitConsumingSignal(*this, mHoverEventSignal, event);
}

bool Actor::EmitInterceptWheelEventSignal(const Dali::WheelEvent& event)
{
  if(mScene && mScene->IsGeometryHittestEnabled())
  {
    return EmitConsumingSignalOr(*this, mInterceptWheelEventSignal, event);
  }
  return EmitConsumingSignal(*this, mInterceptWheelEventSignal, event);
}

bool Actor::DispatchWheelEvent(const Dali::WheelEvent& event)
{
  bool consumed = OnWheelEvent(event);
  consumed      = EmitWheelEventSignal(event) || consumed;
  OnFinalizeWheelEventDispatch(event);
  return consumed;
}

bool Actor::EmitWheelEventSignal(const Dali::WheelEvent& event)
{
  if(mScene && mScene->IsGeometryHittestEnabled())
  {
    return EmitConsumingSignalOr(*this, mWheelEventSignal, event);
  }
  return EmitConsumingSignal(*this, mWheelEventSignal, event);
}

void Actor::EmitVisibilityChangedSignal(bool visible, VisibilityChangeType type)
{
  EmitSignal(*this, mVisibilityChangedSignal, visible, type);
}

void Actor::EmitOnSceneVisibilityChangedSignal(bool visible)
{
  EmitSignal(*this, mOnSceneVisibilityChangedSignal, visible);
}

void Actor::EmitEffectiveVisibilityChangedSignal(bool visible)
{
  EmitSignal(*this, mEffectiveVisibilityChangedSignal, visible);
}

void Actor::EmitLayoutDirectionChangedSignal(LayoutDirection::Type type)
{
  EmitSignal(*this, mLayoutDirectionChangedSignal, type);
}

bool Actor::EmitHitTestResultSignal(Integration::Point point, Vector2 hitPointLocal, uint32_t timeStamp)
{
  bool hit = true;

  if(IsHitTestResultRequired())
  {
    Dali::Actor        handle(this);
    Integration::Point newPoint(point);
    newPoint.SetHitActor(handle);
    newPoint.SetLocalPosition(hitPointLocal);
    Dali::TouchEvent touchEvent = Dali::Integration::NewTouchEvent(timeStamp, newPoint);
    hit                         = mHitTestResultSignal.Emit(handle, touchEvent);
  }
  return hit;
}

Dali::Actor::ChildAddedSignalType& Actor::ChildAddedSignal()
{
  return mParentImpl.ChildAddedSignal();
}

Dali::Actor::ChildRemovedSignalType& Actor::ChildRemovedSignal()
{
  return mParentImpl.ChildRemovedSignal();
}

DevelActor::ChildOrderChangedSignalType& Actor::ChildOrderChangedSignal()
{
  return mParentImpl.ChildOrderChangedSignal();
}

Dali::Actor::LanguageChangedSignalType& Actor::LanguageChangedSignal()
{
  ActorLanguageTable* table = ActorLanguageTable::Get();
  if(DALI_UNLIKELY(!table))
  {
    // No Core on this thread, e.g. a handle used in a destructor after Core destruction. Return a signal that is
    // never emitted, without a table entry or the signal bit, so that connecting and disconnecting stay safe.
    // It is allocated once and intentionally never deleted: a static object could already be destroyed when a
    // destructor uses it during static destruction at exit, because that order is not under our control.
    static auto* const inertSignal = new Dali::Actor::LanguageChangedSignalType();
    return *inertSignal;
  }
  mHasLanguageSignal = true;
  return table->LanguageChangedSignal(*this);
}

void Actor::GetOffScreenRenderTasks(Dali::Vector<Dali::RenderTask>& tasks, bool isForward)
{
}

void Actor::RegisterOffScreenRenderableType(OffScreenRenderable::Type offScreenRenderableType)
{
  if(!!(offScreenRenderableType & OffScreenRenderable::Type::FORWARD))
  {
    DALI_ASSERT_DEBUG((mOffScreenRenderableBitField & OFF_SCREEN_RENDERABLE_TYPE_FORWARD_MASK) != OFF_SCREEN_RENDERABLE_TYPE_FORWARD_MASK && "Off screen renderable type forward registered more than 16 times!");
    mOffScreenRenderableBitField += OFF_SCREEN_RENDERABLE_TYPE_FORWARD_VALUE;
  }
  if(!!(offScreenRenderableType & OffScreenRenderable::Type::BACKWARD))
  {
    DALI_ASSERT_DEBUG((mOffScreenRenderableBitField & OFF_SCREEN_RENDERABLE_TYPE_BACKWARD_MASK) != OFF_SCREEN_RENDERABLE_TYPE_BACKWARD_MASK && "Off screen renderable type backward registered more than 16 times!");
    mOffScreenRenderableBitField += OFF_SCREEN_RENDERABLE_TYPE_BACKWARD_VALUE;
  }
}

void Actor::UnregisterOffScreenRenderableType(OffScreenRenderable::Type offScreenRenderableType)
{
  if(!!(offScreenRenderableType & OffScreenRenderable::Type::FORWARD))
  {
    DALI_ASSERT_DEBUG((mOffScreenRenderableBitField & OFF_SCREEN_RENDERABLE_TYPE_FORWARD_MASK) != 0 && "Off screen renderable type forward not registered before!");
    mOffScreenRenderableBitField -= OFF_SCREEN_RENDERABLE_TYPE_FORWARD_VALUE;
  }
  if(!!(offScreenRenderableType & OffScreenRenderable::Type::BACKWARD))
  {
    DALI_ASSERT_DEBUG((mOffScreenRenderableBitField & OFF_SCREEN_RENDERABLE_TYPE_BACKWARD_MASK) != 0 && "Off screen renderable type backward not registered before!");
    mOffScreenRenderableBitField -= OFF_SCREEN_RENDERABLE_TYPE_BACKWARD_VALUE;
  }
}

OffScreenRenderable::Type Actor::GetOffScreenRenderableType() const
{
  return ((mOffScreenRenderableBitField & OFF_SCREEN_RENDERABLE_TYPE_FORWARD_MASK) ? OffScreenRenderable::Type::FORWARD : OffScreenRenderable::Type::NONE) |
         ((mOffScreenRenderableBitField & OFF_SCREEN_RENDERABLE_TYPE_BACKWARD_MASK) ? OffScreenRenderable::Type::BACKWARD : OffScreenRenderable::Type::NONE);
}

void Actor::RequestRenderTaskReorder()
{
  if(mScene && GetOffScreenRenderableType() != OffScreenRenderable::Type::NONE)
  {
    mScene->GetRenderTaskList().RequestReorder();
  }
}

bool Actor::HasIntrinsicTouchHandling() const
{
  return HasIntrinsicTouchHandlingExternal();
}

bool Actor::OnTouchEvent(const Dali::TouchEvent& touch)
{
  return OnTouchEventExternal(touch);
}

bool Actor::HasIntrinsicHoverHandling() const
{
  return HasIntrinsicHoverHandlingExternal();
}

bool Actor::OnHoverEvent(const Dali::HoverEvent& hover)
{
  return OnHoverEventExternal(hover);
}

bool Actor::HasIntrinsicWheelHandling() const
{
  return HasIntrinsicWheelHandlingExternal();
}

bool Actor::OnWheelEvent(const Dali::WheelEvent& wheel)
{
  return OnWheelEventExternal(wheel);
}

void Actor::OnFinalizeTouchEventDispatch(const Dali::TouchEvent& touch)
{
  OnFinalizeTouchEventDispatchExternal(touch);
}

void Actor::OnFinalizeHoverEventDispatch(const Dali::HoverEvent& hover)
{
  OnFinalizeHoverEventDispatchExternal(hover);
}

void Actor::OnFinalizeWheelEventDispatch(const Dali::WheelEvent& wheel)
{
  OnFinalizeWheelEventDispatchExternal(wheel);
}

uint32_t Actor::AddCacheRenderer(Renderer& renderer)
{
  if(!mCacheRenderers)
  {
    mCacheRenderers = new RendererContainer(GetEventThreadServices(), true);
  }
  return mCacheRenderers->Add(*this, renderer, mIsBlendEquationSet, mBlendEquation);
}

uint32_t Actor::GetCacheRendererCount() const
{
  return mCacheRenderers ? mCacheRenderers->GetCount() : 0u;
}

void Actor::RemoveCacheRenderer(Renderer& renderer)
{
  if(mCacheRenderers)
  {
    mCacheRenderers->Remove(*this, renderer);
  }
}

Actor::Actor(DerivedType derivedType, const SceneGraph::Node& node)
: Object(&node),
  mParentImpl(*this),
  mSizer(*this),
  mParent(nullptr),
  mScene(nullptr),
  mRenderers(nullptr),
  mCacheRenderers(nullptr),
  mParentOrigin(nullptr),
  mPivot(nullptr),
  mGestureData(nullptr),
  mTouchEventSignal(),
  mHoverEventSignal(),
  mWheelEventSignal(),
  mInterceptTouchEventSignal(),
  mInterceptWheelEventSignal(),
  mSceneConnectedSignal(),
  mSceneDisconnectedSignal(),
  mOnRelayoutSignal(),
  mVisibilityChangedSignal(),
  mOnSceneVisibilityChangedSignal(),
  mEffectiveVisibilityChangedSignal(),
  mLayoutDirectionChangedSignal(),
  mHitTestResultSignal(),
  mTargetOrientation(Quaternion::IDENTITY),
  mTargetColor(Color::WHITE),
  mTargetPosition(Vector3::ZERO),
  mTargetScale(Vector3::ONE),
  mUpdateAreaHint(Vector4::ZERO),
  mTouchHitAreaMargin(),
  mName(),
  mSortedDepth(0u),
  mDepth(0u),
  mDepthIndex(0),
  mLayer3DParentsCount(0),
  mIsRoot(ROOT_LAYER == derivedType),
  mIsLayer(LAYER == derivedType || ROOT_LAYER == derivedType),
  mIsOnScene(false),
  mSensitive(true),
  mLeaveRequired(false),
  mFocusable(false),
  mAllowDescendantFocus(true),
  mFocusOnTouchEnabled(false),
  mSceneConnectedSignalled(false),
  mInheritPosition(true),
  mInheritOrientation(true),
  mInheritScale(true),
  mPositionUsesPivot(true),
  mVisible(true),
  mInheritLayoutDirection(true),
  mCaptureAllTouchAfterStart(false),
  mIsBlendEquationSet(false),
  mNeedGesturePropagation(false),
  mEnabled(true),
  mAllowSelfInitiatedTouchOnly(false),
  mTouchPropagationBlocked(false),
  mUseTextureUpdateArea(false),
  mDispatchTouchMotion(true),
  mDispatchHoverMotion(true),
  mIsRenderTaskMappingActor(false),
  mIgnored(false),
  mHasExplicitLanguage(false),
  mHasLanguageSignal(false),
  mLayoutDirection(LayoutDirection::LEFT_TO_RIGHT),
  mDrawMode(DrawMode::NORMAL),
  mColorMode(Node::DEFAULT_COLOR_MODE),
  mChildrenDepthIndexPolicy(DevelActor::ChildrenDepthIndexPolicy::INCREASE),
  mClippingMode(ClippingMode::DISABLED),
  mBlendEquation(Dali::BlendEquation::ADD),
  mOffScreenRenderableBitField(EMPTY_OFF_SCREEN_RENDERABLE_BIT_FIELD)
{
}

void Actor::Initialize()
{
  OnInitialize();

  GetEventThreadServices().RegisterObject(this);
}

Actor::~Actor()
{
  if(DALI_UNLIKELY(!EventThreadServices::IsEventThread()))
  {
    DALI_LOG_ERROR("~Actor[%p] called from non-UI thread! something unknown issue will be happened!\n", this);
  }

  // Remove mParent pointers from children even if we're destroying core,
  // to guard against GetParent() & Unparent() calls from CustomActor destructors.
  UnparentChildren();

  // Guard to allow handle destruction after Core has been destroyed
  if(DALI_LIKELY(EventThreadServices::IsCoreRunning()))
  {
    // Remove the language entries first: UnregisterObject() below emits ObjectDestroyedSignal.
    // Descendants are not notified; they are compared at the next SetLanguage(), attach or default language
    // change that reaches them.
    if(mHasExplicitLanguage || mHasLanguageSignal)
    {
      ActorLanguageTable::Get()->RemoveActor(*this);
      mHasExplicitLanguage = false;
      mHasLanguageSignal   = false;
    }

    if(mRenderers)
    {
      // Detach all renderers before delete container.
      mRenderers->RemoveAll(*this);
    }
    if(mCacheRenderers)
    {
      mCacheRenderers->RemoveAll(*this);
    }

    // Root layer will destroy its node in its own destructor
    if(!mIsRoot)
    {
      DestroyNodeMessage(GetEventThreadServices().GetUpdateManager(), GetNode());

      GetEventThreadServices().UnregisterObject(this);
    }
  }
  // Cleanup renderer list
  delete mRenderers;
  delete mCacheRenderers;

  // Cleanup optional gesture data
  delete mGestureData;

  // Cleanup optional parent origin and anchor
  delete mParentOrigin;
  delete mPivot;
}

void Actor::Add(Actor& child, bool notify)
{
  mParentImpl.Add(child, notify);
}

void Actor::InsertAbove(Internal::Actor& child, Internal::Actor& target)
{
  InsertChild(child, target, true);
}

void Actor::InsertBelow(Internal::Actor& child, Internal::Actor& target)
{
  InsertChild(child, target, false);
}

void Actor::Remove(Actor& child, bool notify)
{
  mParentImpl.Remove(child, notify);
}

void Actor::RemoveAll()
{
  mParentImpl.RemoveAll();
}

void Actor::SwitchParent(Actor& newParent)
{
  DALI_ASSERT_ALWAYS(((this->OnScene()) == (newParent.OnScene())) && "Both of current parent and new parent must have same SceneOn state");

  newParent.Add(*this, false);
}

uint32_t Actor::GetChildCount() const
{
  return mParentImpl.GetChildCount();
}

ActorPtr Actor::GetChildAt(uint32_t index) const
{
  return mParentImpl.GetChildAt(index);
}

ActorContainer& Actor::GetChildrenInternal()
{
  return mParentImpl.GetChildrenInternal();
}

ActorPtr Actor::FindChildByName(const std::string_view& actorName)
{
  return mParentImpl.FindChildByName(actorName);
}

ActorPtr Actor::FindChildById(const uint32_t id)
{
  return mParentImpl.FindChildById(id);
}

void Actor::UnparentChildren()
{
  mParentImpl.UnparentChildren();
}

void Actor::ConnectToScene(uint32_t parentDepth, uint32_t layer3DParentsCount, bool notify)
{
  // This container is used instead of walking the Actor hierarchy.
  // It protects us when the Actor hierarchy is modified during OnSceneConnectionExternal callbacks.
  ActorContainer connectionList;

  if(mScene)
  {
    mScene->RequestRebuildDepthTree();
  }

  // This scene is not interrupted by user callbacks.
  mParentImpl.RecursiveConnectToScene(connectionList, layer3DParentsCount, parentDepth + 1);

  // Notify applications about the newly connected actors.
  for(const auto& actor : connectionList)
  {
    actor->NotifySceneConnection(notify);
  }

  RelayoutRequest();
}

/**
 * This method is called when the Actor is connected to the Scene.
 * The parent must have added its Node to the scene-graph.
 * The child must connect its Node to the parent's Node.
 * This is recursive; the child calls ConnectToScene() for its children.
 */
void Actor::ConnectToSceneGraph()
{
  DALI_ASSERT_DEBUG(mParent != NULL);

  // Reparent Node in next Update
  ConnectNodeMessage(GetEventThreadServices().GetUpdateManager(), GetParent()->GetNode(), GetNode());

  // Request relayout on all actors that are added to the scenegraph
  RelayoutRequest();

  // Notification for Object::Observers
  OnSceneObjectAdd();
}

void Actor::NotifySceneConnection(bool notify)
{
  // Actors can be removed (in a callback), before the on-scene state is reported.
  // The actor may also have been reparented, in which case mSceneConnectedSignalled will be true.
  if(OnScene() && !mSceneConnectedSignalled)
  {
    if(notify)
    {
      // Notification for external (CustomActor) derived classes
      OnSceneConnectionExternal(mDepth);

      if(!mSceneConnectedSignal.Empty())
      {
        Dali::Actor handle(this);
        mSceneConnectedSignal.Emit(handle);
      }
    }

    // Guard against Remove during callbacks
    if(OnScene())
    {
      mSceneConnectedSignalled = true; // signal required next time Actor is removed
    }
  }
}

void Actor::DisconnectFromScene(bool notify)
{
  // This container is used instead of walking the Actor hierachy.
  // It protects us when the Actor hierachy is modified during OnSceneDisconnectionExternal callbacks.
  ActorContainer disconnectionList;

  if(mScene)
  {
    mScene->RequestRebuildDepthTree();
  }

  // This scene is not interrupted by user callbacks
  mParentImpl.RecursiveDisconnectFromScene(disconnectionList);

  // Notify applications about the newly disconnected actors.
  for(const auto& actor : disconnectionList)
  {
    actor->NotifySceneDisconnection(notify);
  }
}

/**
 * This method is called by an actor or its parent, before a node removal message is sent.
 * This is recursive; the child calls DisconnectFromScene() for its children.
 */
void Actor::DisconnectFromSceneGraph()
{
  // Notification for Object::Observers
  OnSceneObjectRemove();
}

void Actor::NotifySceneDisconnection(bool notify)
{
  // Actors can be added (in a callback), before the off-scene state is reported.
  // Also if the actor was added & removed before mSceneConnectedSignalled was set, then we don't notify here.
  // only do this step if there is a scene, i.e. Core is not being shut down
  if(DALI_LIKELY(EventThreadServices::IsCoreRunning()) && !OnScene() && mSceneConnectedSignalled)
  {
    if(notify)
    {
      // Notification for external (CustomActor) derived classes
      OnSceneDisconnectionExternal();

      if(!mSceneDisconnectedSignal.Empty())
      {
        Dali::Actor handle(this);
        mSceneDisconnectedSignal.Emit(handle);
      }
    }

    // Guard against Add during callbacks
    if(!OnScene())
    {
      mSceneConnectedSignalled = false; // signal required next time Actor is added
    }
  }
}

bool Actor::IsNodeConnected() const
{
  return OnScene() && (IsRoot() || GetNode().GetParent());
}

// This method initiates traversal of the actor tree using depth-first
// traversal to set a depth index based on traversal order. It sends a
// single message to update manager to update all the actor's nodes in
// this tree with the depth index. The sceneGraphNodeDepths vector's
// elements are ordered by depth, and could be used to reduce sorting
// in the update thread.
void Actor::RebuildDepthTree()
{
  DALI_LOG_TIMER_START(depthTimer);

  // Vector of scene-graph nodes and their depths to send to UpdateManager
  // in a single message
  OwnerPointer<SceneGraph::NodeDepths> sceneGraphNodeDepths(new SceneGraph::NodeDepths());

  int32_t depthIndex = 1;
  mParentImpl.DepthTraverseActorTree(sceneGraphNodeDepths, depthIndex);

  SetDepthIndicesMessage(GetEventThreadServices().GetUpdateManager(), sceneGraphNodeDepths);
  DALI_LOG_TIMER_END(depthTimer, gLogFilter, Debug::Concise, "Depth tree traversal time: ");
}

void Actor::EmitOnSceneVisibilityChangedSignalRecursively(bool visible)
{
  ActorContainer effectiveVisibilityActors;
  mParentImpl.CollectEffectiveVisibilityActorsRecursively(effectiveVisibilityActors);
  // Notify applications about the newly connected actors.
  for(const auto& actor : effectiveVisibilityActors)
  {
    actor->EmitOnSceneVisibilityChangedSignal(visible);
  }
}

void Actor::EmitEffectiveVisibilityChangedSignalRecursively(bool visible)
{
  ActorContainer effectiveVisibilityActors;
  mParentImpl.CollectEffectiveVisibilityActorsRecursively(effectiveVisibilityActors);
  for(const auto& actor : effectiveVisibilityActors)
  {
    actor->EmitEffectiveVisibilityChangedSignal(visible);
  }
}

void Actor::SetDefaultProperty(Property::Index index, const Property::Value& property)
{
  PropertyHandler::SetDefaultProperty(*this, index, property);
}

Property::Value Actor::GetDefaultProperty(Property::Index index) const
{
  Property::Value value;

  if(!GetCachedPropertyValue(index, value))
  {
    // If property value is not stored in the event-side, then it must be a scene-graph only property
    GetCurrentPropertyValue(index, value);
  }

  return value;
}

Property::Value Actor::GetDefaultPropertyCurrentValue(Property::Index index) const
{
  Property::Value value;

  if(!GetCurrentPropertyValue(index, value))
  {
    // If unable to retrieve scene-graph property value, then it must be an event-side only property
    GetCachedPropertyValue(index, value);
  }

  return value;
}

void Actor::OnNotifyDefaultPropertyAnimation(Animation& animation, Property::Index index, const Property::Value& value, Animation::Type animationType)
{
  PropertyHandler::OnNotifyDefaultPropertyAnimation(*this, animation, index, value, animationType);
}

const PropertyBase* Actor::GetSceneObjectAnimatableProperty(Property::Index index) const
{
  const PropertyBase* property = PropertyHandler::GetSceneObjectAnimatableProperty(index, GetNode());
  if(!property)
  {
    // not our property, ask base
    property = Object::GetSceneObjectAnimatableProperty(index);
  }

  return property;
}

const PropertyInputImpl* Actor::GetSceneObjectInputProperty(Property::Index index) const
{
  const PropertyInputImpl* property = PropertyHandler::GetSceneObjectInputProperty(index, GetNode());
  if(!property)
  {
    // reuse animatable property getter as animatable properties are inputs as well
    // animatable property chains back to Object::GetSceneObjectInputProperty() so all properties get covered
    property = GetSceneObjectAnimatableProperty(index);
  }

  return property;
}

int32_t Actor::GetPropertyComponentIndex(Property::Index index) const
{
  int32_t componentIndex = PropertyHandler::GetPropertyComponentIndex(index);
  if(Property::INVALID_COMPONENT_INDEX == componentIndex)
  {
    // ask base
    componentIndex = Object::GetPropertyComponentIndex(index);
  }

  return componentIndex;
}

const SceneGraph::Node& Actor::GetNode() const
{
  return *static_cast<const SceneGraph::Node*>(mUpdateObject);
}

void Actor::Raise()
{
  CheckParentAndCall(mParent, *this, &ActorParent::RaiseChild);
}

void Actor::Lower()
{
  CheckParentAndCall(mParent, *this, &ActorParent::LowerChild);
}

void Actor::RaiseToTop()
{
  CheckParentAndCall(mParent, *this, &ActorParent::RaiseChildToTop);
}

void Actor::LowerToBottom()
{
  CheckParentAndCall(mParent, *this, &ActorParent::LowerChildToBottom);
}

void Actor::RaiseAbove(Internal::Actor& target)
{
  CheckParentAndCall(mParent, *this, target, &ActorParent::RaiseChildAbove);
}

void Actor::LowerBelow(Internal::Actor& target)
{
  CheckParentAndCall(mParent, *this, target, &ActorParent::LowerChildBelow);
}

void Actor::SetLayoutDirection(LayoutDirection::Type direction)
{
  if(direction == LayoutDirection::INHERIT)
  {
    SetInheritLayoutDirectionEnabled(true);
  }
  else
  {
    mInheritLayoutDirection = false;
    mParentImpl.InheritLayoutDirectionRecursively(direction, true);
  }
}

void Actor::SetInheritLayoutDirectionEnabled(bool inherit)
{
  if(mInheritLayoutDirection != inherit)
  {
    mInheritLayoutDirection = inherit;

    if(inherit)
    {
      if(mParent)
      {
        mParentImpl.InheritLayoutDirectionRecursively(GetParent()->mLayoutDirection);
      }
      else
      {
        ApplyDefaultLayoutDirection();
      }
    }
  }
}

bool Actor::IsInheritLayoutDirectionEnabled() const
{
  return mInheritLayoutDirection;
}

void Actor::ApplyDefaultLayoutDirection()
{
  if(mIsRoot && mInheritLayoutDirection)
  {
    const ActorLanguageTable* table = ActorLanguageTable::Get();
    if(table)
    {
      mParentImpl.InheritLayoutDirectionRecursively(table->GetDefaultLayoutDirection());
    }
  }
}

void Actor::SetLanguage(ConstString language)
{
  ActorLanguageTable* table = ActorLanguageTable::Get();
  if(!table)
  {
    return; // No Core on this thread, e.g. after Core destruction
  }

  if(language.IsEmpty())
  {
    language.Clear();
  }
  if(language == GetLanguage())
  {
    return;
  }

  if(language)
  {
    table->SetExplicitLanguage(*this, language);
    mHasExplicitLanguage = true;
  }
  else
  {
    table->ClearExplicitLanguage(*this);
    mHasExplicitLanguage = false;
  }

  // Compare the inheriting subtree even if the effective language of this actor does not change: removal is not
  // notified, so an actor in it may still hold the value notified before the removal, and once this actor has an
  // explicit language, attaching an ancestor no longer visits it.
  if(table->IsTraversalRequired())
  {
    ActorContainer changedActors;
    mParentImpl.CollectLanguageChanges(*table, table->GetEffectiveLanguage(*this), changedActors);
    table->Emit(changedActors);
  }
}

ConstString Actor::GetLanguage() const
{
  const ActorLanguageTable* table = mHasExplicitLanguage ? ActorLanguageTable::Get() : nullptr;
  return table ? table->GetExplicitLanguage(*this) : ConstString();
}

ConstString Actor::GetEffectiveLanguage() const
{
  const ActorLanguageTable* table = ActorLanguageTable::Get();
  return table ? table->GetEffectiveLanguage(*this) : ConstString();
}

void Actor::SetUpdateAreaHint(const Vector4& updateAreaHint)
{
  mUpdateAreaHint = updateAreaHint;

  // node is being used in a separate thread; queue a message to set the value & base value
  SetUpdateAreaHintMessage(GetEventThreadServices(), GetNode(), updateAreaHint);
}

const Vector4& Actor::GetUpdateAreaHint() const
{
  return mUpdateAreaHint;
}

bool Actor::IsPositionUsesPivotEnabled() const
{
  return mPositionUsesPivot;
}

void Actor::SetIgnored(bool ignored)
{
  // Always send message, even if the value hasn't changed, to ensure the Node is updated
  mIgnored = ignored;

  // Send a message to the update thread to set the ignored state on the Node.
  SetIgnoredMessage(GetEventThreadServices(), GetNode(), ignored);
}

bool Actor::IsIgnored() const
{
  return mIgnored;
}

bool Actor::IsWorldIgnored() const
{
  return GetNode().IsWorldIgnored();
}

void Actor::SetParent(ActorParent* parent, bool notify)
{
  bool emitOnSceneVisible = false;
  bool visiblility        = true;
  if(parent)
  {
    DALI_ASSERT_ALWAYS(!mParent && "Actor cannot have 2 parents");

    mParent            = parent;
    Actor* parentActor = static_cast<Actor*>(parent);
    mScene             = parentActor->mScene;

    if(!EventThreadServices::IsShuttingDown() && // Don't emit signals or send messages during Core destruction
       parentActor->OnScene())
    {
      // Instruct each actor to create a corresponding node in the scene graph
      ConnectToScene(parentActor->GetHierarchyDepth(), parentActor->GetLayer3DParentCount(), notify);

      emitOnSceneVisible = CalculateActorOnSceneVisible(*this);
    }

    // Resolve the name and index for the child properties if any
    ResolveChildProperties();
  }
  else // parent being set to NULL
  {
    if(!EventThreadServices::IsShuttingDown() && // Don't emit signals or send messages during Core destruction
       OnScene())
    {
      emitOnSceneVisible = CalculateActorOnSceneVisible(*this);
      visiblility        = false;
    }

    mParent = nullptr;

    if(!EventThreadServices::IsShuttingDown() && // Don't emit signals or send messages during Core destruction
       OnScene())
    {
      // Disconnect the Node & its children from the scene-graph.
      DisconnectNodeMessage(GetEventThreadServices().GetUpdateManager(), GetNode());

      // Instruct each actor to discard pointers to the scene-graph
      DisconnectFromScene(notify);
    }

    mScene = nullptr;
  }

  if(emitOnSceneVisible)
  {
    // Push the actor at the stack.
    // Note that another actor's visibility could be changed during visibility change callback.
    // So we need to stack those actors, and then use it.
    GetVisibilityChangedActorStack().emplace_back(this);

    // Scene connection/disconnection only affects on-scene visibility, not the pure VISIBLE-property chain,
    // so the effective visibility signal is intentionally not emitted here.
    EmitOnSceneVisibilityChangedSignalRecursively(visiblility);

    // Pop the actor from the stack now
    GetVisibilityChangedActorStack().pop_back();
  }
}

Bounds Actor::CalculateScreenBounds() const
{
  if(mLayer3DParentsCount == 0)
  {
    // We can assume that this actor is under 2d layer. Use faster, but imprecise algorithm
    return CalculateActorScreenBounds(*this);
  }
  else
  {
    return CalculateActorScreenBoundsRenderTaskList(*this);
  }
}

Bounds Actor::CalculateCurrentScreenBounds() const
{
  if(mLayer3DParentsCount == 0)
  {
    // We can assume that this actor is under 2d layer. Use faster, but imprecise algorithm
    return CalculateCurrentActorScreenBounds(*this);
  }
  else
  {
    return CalculateCurrentActorScreenBoundsRenderTaskList(*this);
  }
}

const Vector3& Actor::GetPivotForPosition() const
{
  if(mPositionUsesPivot)
  {
    return GetPivot();
  }
  return Pivot::TOP_LEFT;
}

bool Actor::GetCachedPropertyValue(Property::Index index, Property::Value& value) const
{
  return PropertyHandler::GetCachedPropertyValue(*this, index, value);
}

bool Actor::GetCurrentPropertyValue(Property::Index index, Property::Value& value) const
{
  return PropertyHandler::GetCurrentPropertyValue(*this, index, value);
}

bool Actor::RelayoutDependentOnParent(Dimension::Type dimension)
{
  return mSizer.RelayoutDependentOnParent(dimension);
}

bool Actor::RelayoutDependentOnChildren(Dimension::Type dimension)
{
  return mSizer.RelayoutDependentOnChildrenBase(dimension);
}

bool Actor::RelayoutDependentOnDimension(Dimension::Type dimension, Dimension::Type dependentDimension)
{
  return mSizer.RelayoutDependentOnDimension(dimension, dependentDimension);
}

void Actor::SetPadding(const Vector2& padding, Dimension::Type dimension)
{
  mSizer.SetPadding(padding, dimension);
}

Vector2 Actor::GetPadding(Dimension::Type dimension) const
{
  return mSizer.GetPadding(dimension);
}

void Actor::SetLayoutNegotiated(bool negotiated, Dimension::Type dimension)
{
  mSizer.SetLayoutNegotiated(negotiated, dimension);
}

bool Actor::IsLayoutNegotiated(Dimension::Type dimension) const
{
  return mSizer.IsLayoutNegotiated(dimension);
}

float Actor::GetHeightForWidthBase(float width)
{
  // Can be overridden in derived class
  return mSizer.GetHeightForWidthBase(width);
}

float Actor::GetWidthForHeightBase(float height)
{
  // Can be overridden in derived class
  return mSizer.GetWidthForHeightBase(height);
}

float Actor::CalculateChildSizeBase(const Dali::Actor& child, Dimension::Type dimension)
{
  // Can be overridden in derived class
  return mSizer.CalculateChildSizeBase(child, dimension);
}

bool Actor::RelayoutDependentOnChildrenBase(Dimension::Type dimension)
{
  return mSizer.RelayoutDependentOnChildrenBase(dimension);
}

float Actor::CalculateChildSize(const Dali::Actor& child, Dimension::Type dimension)
{
  // Can be overridden in derived class
  return mSizer.CalculateChildSizeBase(child, dimension);
}

float Actor::GetHeightForWidth(float width)
{
  // Can be overridden in derived class
  return mSizer.GetHeightForWidthBase(width);
}

float Actor::GetWidthForHeight(float height)
{
  // Can be overridden in derived class
  return mSizer.GetWidthForHeightBase(height);
}

float Actor::GetRelayoutSize(Dimension::Type dimension) const
{
  return mSizer.GetRelayoutSize(dimension);
}

void Actor::NegotiateSize(const Vector2& allocatedSize, RelayoutContainer& container)
{
  mSizer.NegotiateSize(allocatedSize, container);
}

void Actor::RelayoutRequest(Dimension::Type dimension)
{
  mSizer.RelayoutRequest(dimension);
}

void Actor::SetMinimumSize(float size, Dimension::Type dimension)
{
  mSizer.SetMinimumSize(size, dimension);
}

float Actor::GetMinimumSize(Dimension::Type dimension) const
{
  return mSizer.GetMinimumSize(dimension);
}

void Actor::SetMaximumSize(float size, Dimension::Type dimension)
{
  mSizer.SetMaximumSize(size, dimension);
}

float Actor::GetMaximumSize(Dimension::Type dimension) const
{
  return mSizer.GetMaximumSize(dimension);
}

void Actor::SetVisibleInternal(bool visible, SendMessage::Type sendMessage)
{
  if(mVisible != visible)
  {
    if(sendMessage == SendMessage::TRUE)
    {
      // node is being used in a separate thread; queue a message to set the value & base value
      SceneGraph::NodePropertyMessage<bool>::Send(GetEventThreadServices(), &GetNode(), &GetNode().mVisible, &AnimatableProperty<bool>::Bake, visible);

      RequestRenderingMessage(GetEventThreadServices().GetUpdateManager());
    }

    // On-scene visibility additionally requires the actor to be connected to a visible scene.
    bool emitOnSceneVisible = this->GetParent() ? CalculateActorOnSceneVisible(*(this->GetParent())) : (OnScene() && mScene->IsVisible());
    // Effective visibility only considers the VISIBLE property of all ancestors, regardless of scene connection.
    bool emitEffectiveVisible = this->GetParent() ? this->GetParent()->IsEffectivelyVisible() : true;

    mVisible = visible;

    // Push the actor at the stack.
    // Note that another actor's visibility could be changed during visibility change callback.
    // So we need to stack those actors, and then use it.
    GetVisibilityChangedActorStack().emplace_back(this);

    // Emit the signal on this actor and all its children
    mParentImpl.EmitVisibilityChangedSignalRecursively(visible, VisibilityChangeType::SELF);

    if(emitOnSceneVisible)
    {
      EmitOnSceneVisibilityChangedSignalRecursively(visible);
    }

    if(emitEffectiveVisible)
    {
      EmitEffectiveVisibilityChangedSignalRecursively(visible);
    }

    // Pop the actor from the stack now
    GetVisibilityChangedActorStack().pop_back();
  }
}

void Actor::SetSiblingOrderOfChild(Actor& child, uint32_t order)
{
  mParentImpl.SetSiblingOrderOfChild(child, order);
}

uint32_t Actor::GetSiblingOrderOfChild(const Actor& child) const
{
  return mParentImpl.GetSiblingOrderOfChild(child);
}

void Actor::RaiseChild(Actor& child)
{
  mParentImpl.RaiseChild(child);
}

void Actor::LowerChild(Actor& child)
{
  mParentImpl.LowerChild(child);
}

void Actor::RaiseChildToTop(Actor& child)
{
  mParentImpl.RaiseChildToTop(child);
}

void Actor::LowerChildToBottom(Actor& child)
{
  mParentImpl.LowerChildToBottom(child);
}

void Actor::RaiseChildAbove(Actor& child, Actor& target)
{
  mParentImpl.RaiseChildAbove(child, target);
}

void Actor::LowerChildBelow(Actor& child, Actor& target)
{
  mParentImpl.LowerChildBelow(child, target);
}

void Actor::InsertChild(Actor& child, Actor& target, bool above)
{
  mParentImpl.InsertChild(child, target, above);
}

} // namespace Internal

} //namespace DALI_NAMESPACE
