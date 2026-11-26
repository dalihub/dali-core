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
#include <dali/internal/event/common/object-impl.h>

// EXTERNAL INCLUDES
#include <algorithm>
#include <mutex>

// INTERNAL INCLUDES
#include <dali/devel-api/object/handle-devel.h>
#include <dali/devel-api/object/property-devel.h>
#include <dali/integration-api/debug.h>
#include <dali/internal/common/const-string.h>
#include <dali/internal/event/animation/constraint-impl.h>
#include <dali/internal/event/common/property-helper.h>
#include <dali/internal/event/common/property-notification-impl.h>
#include <dali/internal/event/common/type-registry-impl.h>
#include <dali/internal/update/animation/scene-graph-constraint-base.h>
#include <dali/internal/update/common/animatable-property.h>
#include <dali/internal/update/common/property-owner-messages.h>
#include <dali/internal/update/common/property-owner.h>
#include <dali/internal/update/common/uniform-map.h>

#include <dali/internal/update/common/animatable-property-messages.h>
#include <dali/internal/update/common/property-batch-free-list.h>
#include <dali/internal/update/common/property-batch-messages.h>
#include <dali/internal/update/common/property-batch.h>

using Dali::Internal::SceneGraph::AnimatableProperty;
using Dali::Internal::SceneGraph::PropertyBase;

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace // unnamed namespace
{
const int32_t SUPPORTED_CAPABILITIES = Dali::Handle::DYNAMIC_PROPERTIES; // Object provides this capability

#if defined(DEBUG_ENABLED)
Debug::Filter* gLogFilter = Debug::Filter::New(Debug::NoLogging, false, "LOG_OBJECT");
#endif

constexpr Property::Index MAX_PER_CLASS_PROPERTY_INDEX = ANIMATABLE_PROPERTY_REGISTRATION_MAX_INDEX;

/// Helper to notify observers
using ObserverNotifyMethod = void (Object::Observer::*)(Object&);

void NotifyObservers(Object& object, Object::ObserverContainer& observers, ObserverNotifyMethod memberFunction)
{
  // Guard Add/Remove observer during observer notifying.
  object.mObserverNotifying = true;

  // Copy observers to prevent changes to vector affecting loop iterator.
  Object::ObserverContainer copiedObservers;
  for(auto&& item : observers)
  {
    copiedObservers.PushBack(item);
  }

  object.mObserverRemoved = false;

  // Notification for observers
  for(auto&& item : copiedObservers)
  {
    if(!object.mObserverRemoved)
    {
      (item->*memberFunction)(object);
    }
    else
    {
      // Notify only if the observer is still in the list.
      // It may be removed during the loop.
      auto iter = observers.Find(item);
      if(iter != observers.End())
      {
        (item->*memberFunction)(object);
      }
    }
  }

  object.mObserverNotifying = false;
}

template<typename PropertyT, uint32_t componentIndex = static_cast<uint32_t>(Property::INVALID_COMPONENT_INDEX)>
void SetValidSceneGraphProperty(EventThreadServices& eventThreadService, const SceneGraph::PropertyOwner& propertyOwner, const AnimatableProperty<PropertyT>& property, const Property::Value& value)
{
  if constexpr(componentIndex == 0 && (std::is_same_v<PropertyT, Dali::Vector2> || std::is_same_v<PropertyT, Dali::Vector3> || std::is_same_v<PropertyT, Dali::Vector4>))
  {
    float floatValue = 0.0f;
    if(value.Get(floatValue))
    {
      SetXComponentMessage<PropertyT>(eventThreadService, propertyOwner, property, floatValue);
    }
  }
  else if constexpr(componentIndex == 1 && (std::is_same_v<PropertyT, Dali::Vector2> || std::is_same_v<PropertyT, Dali::Vector3> || std::is_same_v<PropertyT, Dali::Vector4>))
  {
    float floatValue = 0.0f;
    if(value.Get(floatValue))
    {
      SetYComponentMessage<PropertyT>(eventThreadService, propertyOwner, property, floatValue);
    }
  }
  else if constexpr(componentIndex == 2 && (std::is_same_v<PropertyT, Dali::Vector3> || std::is_same_v<PropertyT, Dali::Vector4>))
  {
    float floatValue = 0.0f;
    if(value.Get(floatValue))
    {
      SetZComponentMessage<PropertyT>(eventThreadService, propertyOwner, property, floatValue);
    }
  }
  else if constexpr(componentIndex == 3 && (std::is_same_v<PropertyT, Dali::Vector4>))
  {
    float floatValue = 0.0f;
    if(value.Get(floatValue))
    {
      SetWComponentMessage<PropertyT>(eventThreadService, propertyOwner, property, floatValue);
    }
  }
  else
  {
    static_assert(componentIndex == static_cast<uint32_t>(Property::INVALID_COMPONENT_INDEX));
    PropertyT convertedValue{};
    if(value.Get(convertedValue))
    {
      BakeMessage<PropertyT>(eventThreadService, propertyOwner, property, convertedValue);
    }
  }
}

} // unnamed namespace

IntrusivePtr<Object> Object::New()
{
  return new Object(nullptr); // no scene object by default
}

void Object::AddObserver(Observer& observer)
{
  DALI_ASSERT_ALWAYS(!mObserverNotifying && "Cannot add observer while notifying Object::Observers");

  // make sure an observer doesn't observe the same object twice
  // otherwise it will get multiple calls to OnSceneObjectAdd(), OnSceneObjectRemove() and ObjectDestroyed()
  DALI_ASSERT_DEBUG(mObservers.End() == mObservers.Find(&observer));

  mObservers.PushBack(&observer);
}

void Object::RemoveObserver(Observer& observer)
{
  // Note : We allow to remove observer during notifying.
  // TODO : Could we assert during notifying in future?

  // Find the observer...
  const auto iter = mObservers.Find(&observer);
  if(iter != mObservers.End())
  {
    mObserverRemoved = true;
    mObservers.Erase(iter);
  }
}

bool Object::Supports(Capability capability) const
{
  return (capability & SUPPORTED_CAPABILITIES);
}

uint32_t Object::GetPropertyCount() const
{
  uint32_t        count = 0u;
  const TypeInfo* typeInfo(GetTypeInfo());
  if(typeInfo)
  {
    count = typeInfo->GetPropertyCount();

    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "Registered Properties:  %d\n", count);
  }

  uint32_t custom = static_cast<uint32_t>(mCustomProperties.Count());
  count += custom;
  DALI_LOG_INFO(gLogFilter, Debug::Verbose, "Custom Properties:  %d\n", custom);

  DALI_LOG_INFO(gLogFilter, Debug::Concise, "Total Properties:   %d\n", count);

  return count;
}

std::string_view Object::GetPropertyName(Property::Index index) const
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index out of bounds");

  // is this a per class or per instance property
  if(index < MAX_PER_CLASS_PROPERTY_INDEX)
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      return typeInfo->GetPropertyName(index);
    }
  }
  else // child property or custom property
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);
    if(custom)
    {
      return custom->name.GetStringView();
    }
  }

  DALI_LOG_ERROR("Property index %d not found\n", index);
  return {};
}

ConstString Object::GetPropertyNameConstString(Property::Index index) const
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index out of bounds");

  if(index < MAX_PER_CLASS_PROPERTY_INDEX)
  {
    const TypeInfo* typeInfo = GetTypeInfo();
    if(typeInfo)
    {
      return typeInfo->GetPropertyNameConstString(index);
    }
  }
  else
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);
    if(custom)
    {
      return custom->name;
    }
  }
  return {};
}

Property::Index Object::GetPropertyIndex(KeyRef key) const
{
  Property::Index index = Property::INVALID_INDEX;

  if(key.mType == Property::Key::Type::STRING)
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      index = typeInfo->GetPropertyIndex(key.mString);
    }
  }

  if((index == Property::INVALID_INDEX) && (mCustomProperties.Count() > 0))
  {
    Property::Index count = PROPERTY_CUSTOM_START_INDEX;
    const auto      end   = mCustomProperties.End();
    for(auto iter = mCustomProperties.Begin(); iter != end; ++iter, ++count)
    {
      CustomPropertyMetadata* custom = static_cast<CustomPropertyMetadata*>(*iter);

      if((key.mType == Property::Key::Type::STRING && custom->name == key.mString) ||
         (key.mType == Property::Key::Type::INDEX && custom->key == key.mIndex))
      {
        if(custom->childPropertyIndex != Property::INVALID_INDEX)
        {
          // If it is a child property, return the child property index
          index = custom->childPropertyIndex;
        }
        else
        {
          index = count;
        }
        break;
      }
    }
  }

  return index;
}

bool Object::IsPropertyWritable(Property::Index index) const
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index is out of bounds");

  bool writable = false;

  // is this a per class or per instance property
  if(index < MAX_PER_CLASS_PROPERTY_INDEX)
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      writable = typeInfo->IsPropertyWritable(index);
    }
  }
  else
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);
    if(custom)
    {
      writable = custom->IsWritable();
    }
  }

  return writable;
}

bool Object::IsPropertyAnimatable(Property::Index index) const
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index is out of bounds");

  bool animatable = false;

  // is this a per class or per instance property
  if(index < MAX_PER_CLASS_PROPERTY_INDEX)
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      animatable = typeInfo->IsPropertyAnimatable(index);
    }
  }
  else
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);
    if(custom)
    {
      animatable = custom->IsAnimatable();
    }
  }

  return animatable;
}

bool Object::IsPropertyAConstraintInput(Property::Index index) const
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index is out of bounds");

  bool isConstraintInput = false;

  // is this a per class or per instance property
  if(index < MAX_PER_CLASS_PROPERTY_INDEX)
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      isConstraintInput = typeInfo->IsPropertyAConstraintInput(index);
    }
  }
  else
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);
    if(custom)
    {
      // ... custom properties can be used as input to a constraint.
      isConstraintInput = true;
    }
  }

  return isConstraintInput;
}

Property::Type Object::GetPropertyType(Property::Index index) const
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index is out of bounds");

  // is this a per class or per instance property
  if(index < MAX_PER_CLASS_PROPERTY_INDEX)
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      return typeInfo->GetPropertyType(index);
    }
  }

  CustomPropertyMetadata* custom = FindCustomProperty(index);
  if(custom)
  {
    return custom->GetType();
  }

  return Property::NONE;
}

void Object::SetProperty(Property::Index index, Property::Value propertyValue)
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index is out of bounds");
  Dali::Handle handle(this);

  bool propertySet(true);

  if(index < DEFAULT_PROPERTY_MAX_COUNT)
  {
    SetDefaultProperty(index, propertyValue);
  }
  else if((index >= PROPERTY_REGISTRATION_START_INDEX) && (index <= PROPERTY_REGISTRATION_MAX_INDEX))
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      typeInfo->SetProperty(this, index, propertyValue);
    }
    else
    {
      // cannot register this property as there is no setter for it.
      // event side properties must have a setter for now so need to be registered
      DALI_LOG_ERROR("Property index %d not found\n", index);
      propertySet = false;
    }
  }
  else if((index >= ANIMATABLE_PROPERTY_REGISTRATION_START_INDEX) && (index <= ANIMATABLE_PROPERTY_REGISTRATION_MAX_INDEX))
  {
    // check whether the animatable property is registered already, if not then register one.
    AnimatablePropertyMetadata* animatableProperty = GetSceneAnimatableProperty(index, &propertyValue);
    if(!animatableProperty)
    {
      DALI_LOG_ERROR("Property index %d not found\n", index);
      propertySet = false;
    }
    else
    {
      // update the cached property value
      animatableProperty->SetPropertyValue(propertyValue);

      const TypeInfo* typeInfo(GetTypeInfo());
      if(typeInfo)
      {
        // will do nothing if additional setter is nullptr
        typeInfo->SetAnimatableProperty(this, index, propertyValue);
      }

      // set the scene graph property value
      SetSceneGraphProperty(index, *animatableProperty, propertyValue);
    }
  }
  else
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);

    if((index >= CHILD_PROPERTY_REGISTRATION_START_INDEX) && (index <= CHILD_PROPERTY_REGISTRATION_MAX_INDEX))
    {
      if(!custom)
      {
        // If the child property is not registered yet, register it.
        custom = new CustomPropertyMetadata({}, propertyValue, Property::READ_WRITE);
        mCustomProperties.PushBack(custom);
      }

      custom->childPropertyIndex = index;

      // Resolve name for the child property
      Object* parent = GetParentObject();
      if(parent)
      {
        const TypeInfo* parentTypeInfo(parent->GetTypeInfo());
        if(parentTypeInfo)
        {
          custom->name = ConstString(parentTypeInfo->GetChildPropertyName(index));
        }
      }
    }

    if(custom)
    {
      if(custom->IsAnimatable())
      {
        // update the cached property value
        custom->SetPropertyValue(propertyValue);

        // set the scene graph property value
        SetSceneGraphProperty(index, *custom, propertyValue);
      }
      else if(custom->IsWritable())
      {
        // update the cached property value
        custom->SetPropertyValue(propertyValue);
      }
      else
      {
        // trying to set value on read only property is no-op
        propertySet = false;
      }
    }
    else
    {
      DALI_LOG_ERROR("Property index %d not found\n", index);
      propertySet = false;
    }
  }

  // Let derived classes know that a property has been set
  // TODO: We should not call this for read-only properties, SetDefaultProperty() && TypeInfo::SetProperty() should return a bool, which would be true if the property is set
  if(propertySet)
  {
    OnPropertySet(index, propertyValue);
    if(!mPropertySetSignal.Empty())
    {
      mPropertySetSignal.Emit(handle, index, propertyValue);
    }
  }
}

Property::Value Object::GetProperty(Property::Index index) const
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index is out of bounds");

  Property::Value value;

  if(index < DEFAULT_PROPERTY_MAX_COUNT)
  {
    value = GetDefaultProperty(index);
  }
  else if((index >= PROPERTY_REGISTRATION_START_INDEX) && (index <= PROPERTY_REGISTRATION_MAX_INDEX))
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      value = typeInfo->GetProperty(this, index);
    }
    else
    {
      DALI_LOG_ERROR("Property index %d not found\n", index);
    }
  }
  else if((index >= ANIMATABLE_PROPERTY_REGISTRATION_START_INDEX) && (index <= ANIMATABLE_PROPERTY_REGISTRATION_MAX_INDEX))
  {
    // check whether the animatable property is registered already, if not then register one.
    // this is needed because property value may have been set as full property and get as a property component
    AnimatablePropertyMetadata* animatableProperty = GetSceneAnimatableProperty(index, nullptr);
    if(animatableProperty)
    {
      const TypeInfo* typeInfo(GetTypeInfo());
      if(typeInfo)
      {
        // call additional getter if set
        value = typeInfo->GetAnimatableProperty(this, index);
      }

      if(value.GetType() == Property::Type::NONE)
      {
        // get the cached animatable property value
        value = animatableProperty->GetPropertyValue();
      }
    }
    else
    {
      DALI_LOG_ERROR("Property index %d not found\n", index);
    }
  }
  else if(mCustomProperties.Count() > 0)
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);
    if(custom)
    {
      // get the cached custom property value
      value = custom->GetPropertyValue();
    }
    else
    {
      DALI_LOG_ERROR("Property index %d not found\n", index);
    }
  } // if custom

  return value;
}

Property::Value Object::GetCurrentProperty(Property::Index index) const
{
  DALI_ASSERT_ALWAYS(index > Property::INVALID_INDEX && "Property index is out of bounds");

  Property::Value value;

  if(index < DEFAULT_PROPERTY_MAX_COUNT)
  {
    value = GetDefaultPropertyCurrentValue(index);
  }
  else if((index >= PROPERTY_REGISTRATION_START_INDEX) && (index <= PROPERTY_REGISTRATION_MAX_INDEX))
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      value = typeInfo->GetProperty(this, index);
    }
    else
    {
      DALI_LOG_ERROR("Property index %d not found\n", index);
    }
  }
  else if((index >= ANIMATABLE_PROPERTY_REGISTRATION_START_INDEX) && (index <= ANIMATABLE_PROPERTY_REGISTRATION_MAX_INDEX))
  {
    // check whether the animatable property is registered already, if not then register one.
    // this is needed because property value may have been set as full property and get as a property component
    AnimatablePropertyMetadata* animatableProperty = GetSceneAnimatableProperty(index, nullptr);
    if(animatableProperty)
    {
      // get the animatable property value
      value = GetCurrentPropertyValue(*animatableProperty);
    }
    else
    {
      DALI_LOG_ERROR("Property index %d not found\n", index);
    }
  }
  else if(mCustomProperties.Count() > 0)
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);
    if(custom)
    {
      // get the custom property value
      value = GetCurrentPropertyValue(*custom);
    }
    else
    {
      DALI_LOG_ERROR("Property index %d not found\n", index);
    }
  } // if custom

  return value;
}

void Object::GetPropertyIndices(Property::IndexContainer& indices) const
{
  indices.Clear();

  // Manual Properties
  const TypeInfo* typeInfo(GetTypeInfo());
  if(typeInfo)
  {
    typeInfo->GetPropertyIndices(indices);
  }

  // Custom Properties
  if(mCustomProperties.Count() > 0)
  {
    indices.Reserve(indices.Size() + mCustomProperties.Count());

    auto       iter    = mCustomProperties.Begin();
    const auto endIter = mCustomProperties.End();
    int32_t    i       = 0;
    for(; iter != endIter; ++iter, ++i)
    {
      CustomPropertyMetadata* custom = static_cast<CustomPropertyMetadata*>(*iter);
      if(custom->childPropertyIndex != Property::INVALID_INDEX)
      {
        // If it is a child property, add the child property index
        indices.PushBack(custom->childPropertyIndex);
      }
      else
      {
        indices.PushBack(PROPERTY_CUSTOM_START_INDEX + i);
      }
    }
  }
}

void Object::SetProperties(const Property::Map& properties)
{
  const auto count = properties.Count();
  for(auto position = 0u; position < count; ++position)
  {
    // GetKeyAt and GetValue both return references which means no potential copying of maps/arrays.
    // Iterating twice to get the value we want should still be fairly quick in a Property::Map.

    const auto& key           = properties.GetKeyAt(position);
    const auto  propertyIndex = (key.type == Property::Key::Type::INDEX) ? key.indexKey : GetPropertyIndex(key);

    if(propertyIndex != Property::INVALID_INDEX)
    {
      const auto& value = properties.GetValue(position);
      SetProperty(propertyIndex, value);
    }
  }
}

void Object::GetProperties(Property::Map& properties)
{
  properties.Clear();

  Property::IndexContainer indexContainer;
  GetPropertyIndices(indexContainer);

  for(auto index : indexContainer)
  {
    properties[index] = GetProperty(index);
  }
}

void Object::ReserveCustomProperties(int propertyCount)
{
  mCustomProperties.Reserve(propertyCount);
  const SceneGraph::PropertyOwner& sceneObject = GetSceneObject();
  ReservePropertiesMessage(const_cast<EventThreadServices&>(GetEventThreadServices()), sceneObject, propertyCount);
}

Property::Index Object::RegisterProperty(std::string_view name, Property::Value propertyValue)
{
  return RegisterProperty(name, Property::INVALID_KEY, std::move(propertyValue), Property::ANIMATABLE, true);
}

Property::Index Object::RegisterProperty(std::string_view name, Property::Index key, Property::Value propertyValue, bool checkForUniqueName)
{
  return RegisterProperty(name, key, std::move(propertyValue), Property::ANIMATABLE, checkForUniqueName);
}

Property::Index Object::RegisterProperty(std::string_view     name,
                                         Property::Value      propertyValue,
                                         Property::AccessMode accessMode)
{
  return RegisterProperty(name, Property::INVALID_KEY, std::move(propertyValue), accessMode, true);
}

Property::Index Object::RegisterProperty(std::string_view     name,
                                         Property::Index      key,
                                         Property::Value      propertyValue,
                                         Property::AccessMode accessMode,
                                         bool                 checkForUniqueName)
{
  auto constString = ConstString(name);

  // If property with the required key already exists, then just set it.
  // Don't search names if checkForUniqueName is false.
  Property::Index index = Property::INVALID_INDEX;
  if(key != Property::INVALID_KEY) // Try integer key first if it's valid
  {
    index = GetPropertyIndex(key);
  }
  if(index == Property::INVALID_INDEX && checkForUniqueName) // try name search if requested
  {
    index = GetPropertyIndex(constString);
  }

  if(index != Property::INVALID_INDEX) // If there was a valid index found by either key, set it.
  {
    SetProperty(index, std::move(propertyValue));
  }
  else
  {
    // Otherwise register the property
    if(Property::ANIMATABLE == accessMode)
    {
      index = RegisterSceneGraphProperty(
        constString,
        key,
        PROPERTY_CUSTOM_START_INDEX + static_cast<Property::Index>(mCustomProperties.Count()),
        std::move(propertyValue));
      AddUniformMapping(index, constString);
    }
    else
    {
      // Add entry to the property lookup
      index = PROPERTY_CUSTOM_START_INDEX + static_cast<Property::Index>(mCustomProperties.Count());

      CustomPropertyMetadata* customProperty =
        new CustomPropertyMetadata(constString, std::move(propertyValue), accessMode);

      // Resolve index for the child property
      Object* parent = GetParentObject();
      if(parent)
      {
        const TypeInfo* parentTypeInfo(parent->GetTypeInfo());
        if(parentTypeInfo)
        {
          Property::Index childPropertyIndex = parentTypeInfo->GetChildPropertyIndex(customProperty->name);
          if(childPropertyIndex != Property::INVALID_INDEX)
          {
            customProperty->childPropertyIndex = childPropertyIndex;
            index                              = childPropertyIndex;
          }
        }
      }

      mCustomProperties.PushBack(customProperty);
    }
  }

  return index;
}

bool Object::DoesCustomPropertyExist(Property::Index index)
{
  auto metadata = FindCustomProperty(index);
  return metadata != nullptr;
}

Dali::PropertyNotification Object::AddPropertyNotification(Property::Index                index,
                                                           int32_t                        componentIndex,
                                                           const Dali::PropertyCondition& condition)
{
  if(index >= DEFAULT_PROPERTY_MAX_COUNT)
  {
    if(index <= PROPERTY_REGISTRATION_MAX_INDEX)
    {
      DALI_ABORT("Property notification added to event side only property.");
    }
    else if((index >= ANIMATABLE_PROPERTY_REGISTRATION_START_INDEX) && (index <= ANIMATABLE_PROPERTY_REGISTRATION_MAX_INDEX))
    {
      // check whether the animatable property is registered already, if not then register one.
      AnimatablePropertyMetadata* animatable = GetSceneAnimatableProperty(index, nullptr);
      DALI_ASSERT_ALWAYS(animatable && "Property index is invalid");
    }
    else if(mCustomProperties.Count() > 0)
    {
      CustomPropertyMetadata* custom = FindCustomProperty(index);
      DALI_ASSERT_ALWAYS(custom && "Invalid property index");
      DALI_ASSERT_ALWAYS(custom->IsAnimatable() && "Property notification added to event side only property.");
    }
  }

  Dali::Handle self(this);
  Property     target(self, index);

  PropertyNotificationPtr    internal = PropertyNotification::New(target, componentIndex, condition);
  Dali::PropertyNotification propertyNotification(internal.Get());

  if(!mPropertyNotifications)
  {
    mPropertyNotifications = new PropertyNotificationContainer;
  }
  mPropertyNotifications->push_back(propertyNotification);

  return propertyNotification;
}

void Object::RemovePropertyNotification(Dali::PropertyNotification propertyNotification)
{
  if(mPropertyNotifications)
  {
    auto iter = mPropertyNotifications->begin();
    while(iter != mPropertyNotifications->end())
    {
      if(*iter == propertyNotification)
      {
        mPropertyNotifications->erase(iter);
        // As we can't ensure all references are removed, we can just disable
        // the notification.
        GetImplementation(propertyNotification).Disable();
        return;
      }
      ++iter;
    }
  }
}

void Object::RemovePropertyNotifications()
{
  if(mPropertyNotifications)
  {
    auto iter = mPropertyNotifications->begin();
    while(iter != mPropertyNotifications->end())
    {
      // As we can't ensure all references are removed, we can just disable
      // the notification.
      GetImplementation(*iter).Disable();
      ++iter;
    }

    mPropertyNotifications->clear();
  }
}

void Object::NotifyPropertyAnimation(Animation& animation, Property::Index index, const Property::Value& value, Animation::Type animationType)
{
  if(index < DEFAULT_PROPERTY_MAX_COUNT)
  {
    OnNotifyDefaultPropertyAnimation(animation, index, value, animationType);
  }
  else
  {
    PropertyMetadata* propertyMetadata = nullptr;
    if((index >= ANIMATABLE_PROPERTY_REGISTRATION_START_INDEX) && (index <= ANIMATABLE_PROPERTY_REGISTRATION_MAX_INDEX))
    {
      propertyMetadata = FindAnimatableProperty(index);
    }
    else
    {
      CustomPropertyMetadata* custom = FindCustomProperty(index);
      if(custom && custom->IsAnimatable())
      {
        propertyMetadata = custom;
      }
    }

    if(propertyMetadata)
    {
      switch(animationType)
      {
        case Animation::TO:
        case Animation::BETWEEN:
        {
          // Update the cached property value
          propertyMetadata->SetPropertyValue(value);
          break;
        }
        case Animation::BY:
        {
          // Adjust the cached property value
          propertyMetadata->AdjustPropertyValueBy(value);
          break;
        }
      }
    }
  }
}

void Object::AddUniformMapping(Property::Index propertyIndex, ConstString uniformName) const
{
  // Get the address of the property if it's a scene property
  const PropertyInputImpl* propertyPtr = GetSceneObjectInputProperty(propertyIndex);

  // Check instead for newly registered properties
  if(propertyPtr == nullptr)
  {
    PropertyMetadata* animatable = FindAnimatableProperty(propertyIndex);
    if(animatable)
    {
      propertyPtr = animatable->GetSceneGraphProperty();
    }
  }

  if(propertyPtr == nullptr)
  {
    PropertyMetadata* custom = FindCustomProperty(propertyIndex);
    if(custom)
    {
      propertyPtr = custom->GetSceneGraphProperty();
    }
  }

  if(propertyPtr)
  {
    const SceneGraph::PropertyOwner& sceneObject = GetSceneObject();

    SceneGraph::UniformPropertyMapping map(uniformName, propertyPtr);
    // Message takes ownership of Uniform map (and will delete it after copy)
    AddUniformMapMessage(const_cast<EventThreadServices&>(GetEventThreadServices()), sceneObject, map);
  }
}

void Object::RemoveUniformMapping(const std::string& uniformName) const
{
  const SceneGraph::PropertyOwner& sceneObject = GetSceneObject();
  RemoveUniformMapMessage(const_cast<EventThreadServices&>(GetEventThreadServices()), sceneObject, ConstString(uniformName));
}

void Object::ApplyConstraint(ConstraintBase& constraint)
{
  if(!mConstraints)
  {
    mConstraints = new ConstraintContainer;
  }
  ConstraintAnimatableProperty(constraint, constraint.GetTargetProperty(), true);
  mConstraints->push_back(Dali::Constraint(&constraint));
}

void Object::RemoveConstraint(ConstraintBase& constraint)
{
  // nullptr if the Constraint sources are destroyed before Constraint::Apply()
  if(mConstraints)
  {
    ConstraintIter it(std::find(mConstraints->begin(), mConstraints->end(), Dali::Constraint(&constraint)));
    if(it != mConstraints->end())
    {
      mConstraints->erase(it);
      ConstraintAnimatableProperty(constraint, constraint.GetTargetProperty(), false);
    }
  }
}

void Object::RemoveConstraints()
{
  // guard against constraint sending messages during core destruction
  if(mConstraints && EventThreadServices::IsCoreRunning())
  {
    for(auto&& item : *mConstraints)
    {
      ConstraintBase& constraint = GetImplementation(item);
      constraint.RemoveInternal();
      ConstraintAnimatableProperty(constraint, constraint.GetTargetProperty(), false);
    }

    delete mConstraints;
    mConstraints = nullptr;
  }
}

void Object::RemoveConstraints(uint32_t tag)
{
  // guard against constraint sending messages during core destruction
  if(mConstraints && EventThreadServices::IsCoreRunning())
  {
    auto iter(mConstraints->begin());
    while(iter != mConstraints->end())
    {
      ConstraintBase& constraint = GetImplementation(*iter);
      if(constraint.GetTag() == tag)
      {
        constraint.RemoveInternal();
        ConstraintAnimatableProperty(constraint, constraint.GetTargetProperty(), false);
        iter = mConstraints->erase(iter);
      }
      else
      {
        ++iter;
      }
    }

    if(mConstraints->empty())
    {
      delete mConstraints;
      mConstraints = nullptr;
    }
  }
}

void Object::RemoveConstraints(uint32_t tagBegin, uint32_t tagEnd)
{
  // guard against constraint sending messages during core destruction
  if(mConstraints && tagBegin < tagEnd && EventThreadServices::IsCoreRunning())
  {
    auto iter(mConstraints->begin());
    while(iter != mConstraints->end())
    {
      ConstraintBase& constraint = GetImplementation(*iter);
      const uint32_t  tag        = constraint.GetTag();
      if(tagBegin <= tag && tag < tagEnd)
      {
        constraint.RemoveInternal();
        ConstraintAnimatableProperty(constraint, constraint.GetTargetProperty(), false);
        iter = mConstraints->erase(iter);
      }
      else
      {
        ++iter;
      }
    }

    if(mConstraints->empty())
    {
      delete mConstraints;
      mConstraints = nullptr;
    }
  }
}

void Object::SetTypeInfo(const TypeInfo* typeInfo)
{
  mTypeInfo = typeInfo;
}

const SceneGraph::PropertyOwner& Object::GetSceneObject() const
{
  if(!mUpdateObject)
  {
    auto                                    sceneObject = SceneGraph::PropertyOwner::New();
    OwnerPointer<SceneGraph::PropertyOwner> transferOwnership(sceneObject);
    mUpdateObject = sceneObject;
    AddObjectMessage(const_cast<EventThreadServices&>(GetEventThreadServices()).GetUpdateManager(), transferOwnership);
  }
  DALI_ASSERT_DEBUG(mUpdateObject && "there must always be a scene object");
  return *mUpdateObject;
}

const PropertyBase* Object::GetSceneObjectAnimatableProperty(Property::Index index) const
{
  const SceneGraph::PropertyBase* property = nullptr;
  if(index >= ANIMATABLE_PROPERTY_REGISTRATION_START_INDEX && index <= ANIMATABLE_PROPERTY_REGISTRATION_MAX_INDEX)
  {
    AnimatablePropertyMetadata* animatable = GetSceneAnimatableProperty(index, nullptr);
    DALI_ASSERT_ALWAYS(animatable && "Property index is invalid");

    property = animatable->GetSceneGraphProperty();
  }
  else if((index >= CHILD_PROPERTY_REGISTRATION_START_INDEX) && // Child properties are also stored as custom properties
          (index <= PROPERTY_CUSTOM_MAX_INDEX))
  {
    CustomPropertyMetadata* custom = FindCustomProperty(index);
    DALI_ASSERT_ALWAYS(custom && "Property index is invalid");

    property = custom->GetSceneGraphProperty();
  }
  return property;
}

const PropertyInputImpl* Object::GetSceneObjectInputProperty(Property::Index index) const
{
  // reuse animatable version as they are inputs as well
  return GetSceneObjectAnimatableProperty(index);
}

int32_t Object::GetPropertyComponentIndex(Property::Index index) const
{
  int32_t componentIndex = Property::INVALID_COMPONENT_INDEX;

  if((index >= ANIMATABLE_PROPERTY_REGISTRATION_START_INDEX) && (index <= ANIMATABLE_PROPERTY_REGISTRATION_MAX_INDEX))
  {
    // check whether the animatable property is registered already, if not then register one.
    AnimatablePropertyMetadata* animatableProperty = GetSceneAnimatableProperty(index, nullptr);
    if(animatableProperty)
    {
      componentIndex = animatableProperty->componentIndex;
    }
  }
  if(Property::INVALID_COMPONENT_INDEX == componentIndex)
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      componentIndex = typeInfo->GetComponentIndex(index);
    }
  }

  return componentIndex;
}

Handle::PropertySetSignalType& Object::PropertySetSignal()
{
  return mPropertySetSignal;
}

Object::Object(const SceneGraph::PropertyOwner* sceneObject)
: EventThreadServicesHolder(EventThreadServices::Get()),
  mUpdateObject(sceneObject),
  mTypeInfo(nullptr),
  mConstraints(nullptr),
  mPropertyNotifications(nullptr),
  mPropertyBatch(nullptr),
  mObserverNotifying(false),
  mObserverRemoved(false)
{
}

Object::~Object()
{
  if(DALI_UNLIKELY(!EventThreadServices::IsEventThread()))
  {
    if(nullptr != mUpdateObject)
    {
      DALI_LOG_ERROR("~Object[%p] called from non-UI thread! something unknown issue will be happened!\n", this);
    }
  }

  // Release any pending property batch before other teardown
  // to prevent dangling pointer in dirty list)
  ReleasePendingPropertyBatch();

  // Disable property notifications in scene graph
  DisablePropertyNotifications();

  delete mConstraints;
  delete mPropertyNotifications;

  // Guard to allow handle destruction after Core has been destroyed
  if(EventThreadServices::IsCoreRunning())
  {
    if(nullptr != mUpdateObject)
    {
      RemoveObjectMessage(GetEventThreadServices().GetUpdateManager(), mUpdateObject);
    }
  }
}

void Object::OnDestroy()
{
  // Notify object destroyed first.
  NotifyObservers(*this, mObservers, &Object::Observer::ObjectDestroyed);

  // Note : We don't need to restore mObserverNotifying to false as we are in delete the object.
  // If someone call AddObserver after this, assert.
  mObserverNotifying = true;

  // Remove all observers
  mObserverRemoved = true;
  mObservers.Clear();

  // Note : You MUST call base class OnDestroy if you are deriving this method.
  BaseObject::OnDestroy();
}

void Object::OnSceneObjectAdd()
{
  DALI_ASSERT_ALWAYS(!mObserverNotifying && "Should not be call OnSceneObjectAdd while notifying observers");

  NotifyObservers(*this, mObservers, &Object::Observer::SceneObjectAdded);

  // enable property notifications in scene graph
  EnablePropertyNotifications();
}

void Object::OnSceneObjectRemove()
{
  DALI_ASSERT_ALWAYS(!mObserverNotifying && "Should not be call OnSceneObjectRemove while notifying observers");

  NotifyObservers(*this, mObservers, &Object::Observer::SceneObjectRemoved);

  // disable property notifications in scene graph
  DisablePropertyNotifications();
}

const TypeInfo* Object::GetTypeInfo() const
{
  if(!mTypeInfo)
  {
    // This uses a dynamic_cast so can be quite expensive so we only really want to do it once
    // especially as the type-info does not change during the life-time of an application

    TypeRegistry::TypeInfoPointer typeInfoHandle = TypeRegistry::Get()->GetTypeInfo(this);
    if(typeInfoHandle)
    {
      mTypeInfo = typeInfoHandle.Get(); // just a raw pointer to use, ownership is kept
    }
  }

  return mTypeInfo;
}

CustomPropertyMetadata* Object::FindCustomProperty(Property::Index index) const
{
  CustomPropertyMetadata* property = nullptr;
  if((index >= CHILD_PROPERTY_REGISTRATION_START_INDEX) && (index <= CHILD_PROPERTY_REGISTRATION_MAX_INDEX))
  {
    for(std::size_t arrayIndex = 0; arrayIndex < mCustomProperties.Count(); arrayIndex++)
    {
      CustomPropertyMetadata* custom = static_cast<CustomPropertyMetadata*>(mCustomProperties[arrayIndex]);
      if(custom->childPropertyIndex == index)
      {
        property = custom;
      }
    }
  }
  else
  {
    int32_t arrayIndex = index - PROPERTY_CUSTOM_START_INDEX;
    if(arrayIndex >= 0)
    {
      if(arrayIndex < static_cast<int32_t>(mCustomProperties.Count())) // we can only access the first 2 billion custom properties
      {
        property = static_cast<CustomPropertyMetadata*>(mCustomProperties[arrayIndex]);
      }
    }
  }
  return property;
}

AnimatablePropertyMetadata* Object::FindAnimatableProperty(Property::Index index) const
{
  for(auto&& entry : mAnimatableProperties)
  {
    AnimatablePropertyMetadata* property = static_cast<AnimatablePropertyMetadata*>(entry);
    if(property->index == index)
    {
      return property;
    }
  }
  return nullptr;
}

Property::Index Object::RegisterSceneGraphProperty(ConstString name, Property::Index key, Property::Index index, Property::Value propertyValue) const
{
  // Create a new property
  Dali::Internal::OwnerPointer<PropertyBase> newProperty;

  // DevelProperty::EXTENTS cannot be a case label of a Property::Type switch.
  DALI_ASSERT_ALWAYS(propertyValue.GetType() != DevelProperty::EXTENTS && "Property type is not animatable");

  switch(propertyValue.GetType())
  {
    case Property::BOOLEAN:
    {
      newProperty = new AnimatableProperty<bool>(propertyValue.Get<bool>());
      break;
    }

    case Property::INTEGER:
    {
      newProperty = new AnimatableProperty<int32_t>(propertyValue.Get<int32_t>());
      break;
    }

    case Property::FLOAT:
    {
      newProperty = new AnimatableProperty<float>(propertyValue.Get<float>());
      break;
    }

    case Property::VECTOR2:
    {
      newProperty = new AnimatableProperty<Vector2>(propertyValue.Get<Vector2>());
      break;
    }

    case Property::VECTOR3:
    {
      newProperty = new AnimatableProperty<Vector3>(propertyValue.Get<Vector3>());
      break;
    }

    case Property::VECTOR4:
    {
      newProperty = new AnimatableProperty<Vector4>(propertyValue.Get<Vector4>());
      break;
    }

    case Property::MATRIX:
    {
      newProperty = new AnimatableProperty<Matrix>(propertyValue.Get<Matrix>());
      break;
    }

    case Property::MATRIX3:
    {
      newProperty = new AnimatableProperty<Matrix3>(propertyValue.Get<Matrix3>());
      break;
    }

    case Property::ROTATION:
    {
      newProperty = new AnimatableProperty<Quaternion>(propertyValue.Get<Quaternion>());
      break;
    }

    case Property::RECTANGLE:
    case Property::STRING:
    case Property::ARRAY:
    case Property::MAP:
    case Property::INSETS:
    case Property::NONE:
    {
      DALI_ASSERT_ALWAYS(!"Property type is not animatable");
      break;
    }
  }

  // get the scene property owner
  const SceneGraph::PropertyOwner& scenePropertyOwner = GetSceneObject();
  // keep a local pointer to the property as the OwnerPointer will pass its copy to the message
  const PropertyBase* property = newProperty.Get();
  if(index >= PROPERTY_CUSTOM_START_INDEX)
  {
    DALI_ASSERT_ALWAYS(index <= PROPERTY_CUSTOM_MAX_INDEX && "Too many custom properties have been registered");

    mCustomProperties.PushBack(new CustomPropertyMetadata(name, key, std::move(propertyValue), property));
  }
  else
  {
    mAnimatableProperties.PushBack(new AnimatablePropertyMetadata(index, std::move(propertyValue), property));
  }

  // queue a message to add the property
  InstallCustomPropertyMessage(const_cast<EventThreadServices&>(GetEventThreadServices()), scenePropertyOwner, newProperty); // Message takes ownership

  return index;
}

void Object::RegisterAnimatableProperty(const TypeInfo&        typeInfo,
                                        Property::Index        index,
                                        const Property::Value* value) const
{
  // If the property is not a component of a base property, register the whole property itself.
  auto            propertyName = ConstString(typeInfo.GetPropertyName(index));
  Property::Value initialValue;
  bool            valueSet = false;

  if(value)
  {
    initialValue = *value;

    // Check whether value type is match with property type.
    auto propertyType = typeInfo.GetPropertyType(index);
    if(propertyType == Property::NONE || initialValue.ConvertType(propertyType))
    {
      valueSet = true;
    }
  }

  if(!valueSet)
  {
    initialValue = typeInfo.GetPropertyDefaultValue(index); // recurses type hierarchy
    if(Property::NONE == initialValue.GetType())
    {
      initialValue = Property::Value(typeInfo.GetPropertyType(index)); // recurses type hierarchy
    }
  }
  RegisterSceneGraphProperty(propertyName, Property::INVALID_KEY, index, std::move(initialValue));

  // Add uniform mapping automatically only if index is not rage of WITHOUT_UNIFORM.
  if(!(ANIMATABLE_PROPERTY_WITHOUT_UNIFORM_REGISTRATION_START_INDEX <= index && index <= ANIMATABLE_PROPERTY_WITHOUT_UNIFORM_REGISTRATION_MAX_INDEX))
  {
    AddUniformMapping(index, propertyName);
  }
}

AnimatablePropertyMetadata* Object::GetSceneAnimatableProperty(Property::Index index, const Property::Value* value) const
{
  // property range already checked by calling methods
  // check whether the animatable property is registered already, if not then register one.
  AnimatablePropertyMetadata* animatableProperty = FindAnimatableProperty(index);
  if(!animatableProperty)
  {
    const TypeInfo* typeInfo(GetTypeInfo());
    if(typeInfo)
    {
      Property::Index basePropertyIndex = typeInfo->GetBasePropertyIndex(index);
      if(basePropertyIndex == Property::INVALID_INDEX)
      {
        // If the property is not a component of a base property, register the whole property itself.
        RegisterAnimatableProperty(*typeInfo, index, value);
      }
      else
      {
        // Since the property is a component of a base property, check whether the base property is registered.
        animatableProperty = FindAnimatableProperty(basePropertyIndex);
        if(!animatableProperty)
        {
          // If the base property is not registered yet, register the base property first.
          RegisterAnimatableProperty(*typeInfo, basePropertyIndex, value);
          DALI_ASSERT_ALWAYS(mAnimatableProperties.Size() > 0u && "Something wrong when we register animatable base property!");

          animatableProperty = static_cast<AnimatablePropertyMetadata*>(mAnimatableProperties[mAnimatableProperties.Size() - 1]);
        }

        // Create the metadata for the property component.
        mAnimatableProperties.PushBack(new AnimatablePropertyMetadata(index, typeInfo->GetComponentIndex(index), animatableProperty->value, animatableProperty->GetSceneGraphProperty()));
      }
      DALI_ASSERT_ALWAYS(mAnimatableProperties.Size() > 0u && "Something wrong when we register new animatable property!");

      // The metadata has just been added and therefore should be in the end of the vector.
      animatableProperty = static_cast<AnimatablePropertyMetadata*>(mAnimatableProperties[mAnimatableProperties.Size() - 1]);
    }
  }

  return animatableProperty;
}

void Object::ResolveChildProperties()
{
  // Resolve index for the child property
  Object* parent = GetParentObject();
  if(parent)
  {
    const TypeInfo* parentTypeInfo(parent->GetTypeInfo());
    if(parentTypeInfo)
    {
      // Go through each custom property
      for(auto&& entry : mCustomProperties)
      {
        CustomPropertyMetadata* customProperty = static_cast<CustomPropertyMetadata*>(entry);

        if(customProperty->name.IsEmpty())
        {
          if(customProperty->childPropertyIndex != Property::INVALID_INDEX)
          {
            // Resolve name for any child property with no name
            customProperty->name = ConstString(parentTypeInfo->GetChildPropertyName(customProperty->childPropertyIndex));
          }
        }
        else
        {
          Property::Index childPropertyIndex = parentTypeInfo->GetChildPropertyIndex(customProperty->name);
          if(childPropertyIndex != Property::INVALID_INDEX)
          {
            // Resolve index for any property with a name that matches the parent's child property name
            customProperty->childPropertyIndex = childPropertyIndex;
          }
        }
      }
    }
  }
}

void Object::SetDefaultProperty(Property::Index index, const Property::Value& property)
{
  // do nothing
}

Property::Value Object::GetDefaultProperty(Property::Index index) const
{
  return Property::Value();
}

Property::Value Object::GetDefaultPropertyCurrentValue(Property::Index index) const
{
  return GetDefaultProperty(index);
}

void Object::EnablePropertyNotifications()
{
  if(mPropertyNotifications)
  {
    for(auto&& element : *mPropertyNotifications)
    {
      GetImplementation(element).Enable();
    }
  }
}

void Object::DisablePropertyNotifications()
{
  if(mPropertyNotifications)
  {
    for(auto&& element : *mPropertyNotifications)
    {
      GetImplementation(element).Disable();
    }
  }
}

Property::Value Object::GetCurrentPropertyValue(const PropertyMetadata& entry) const
{
  Property::Value value;

  if(!entry.IsAnimatable())
  {
    value = entry.GetPropertyValue();
  }
  else
  {
    switch(entry.GetType())
    {
      case Property::BOOLEAN:
      {
        const AnimatableProperty<bool>* property = static_cast<const AnimatableProperty<bool>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        value = property->Get();
        break;
      }

      case Property::INTEGER:
      {
        const AnimatableProperty<int32_t>* property = static_cast<const AnimatableProperty<int32_t>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        value = property->Get();
        break;
      }

      case Property::FLOAT:
      {
        const AnimatableProperty<float>* property = static_cast<const AnimatableProperty<float>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        value = property->Get();
        break;
      }

      case Property::VECTOR2:
      {
        const AnimatableProperty<Vector2>* property = static_cast<const AnimatableProperty<Vector2>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        if(entry.componentIndex == 0)
        {
          value = property->Get().x;
        }
        else if(entry.componentIndex == 1)
        {
          value = property->Get().y;
        }
        else
        {
          value = property->Get();
        }
        break;
      }

      case Property::VECTOR3:
      {
        const AnimatableProperty<Vector3>* property = static_cast<const AnimatableProperty<Vector3>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        if(entry.componentIndex == 0)
        {
          value = property->Get().x;
        }
        else if(entry.componentIndex == 1)
        {
          value = property->Get().y;
        }
        else if(entry.componentIndex == 2)
        {
          value = property->Get().z;
        }
        else
        {
          value = property->Get();
        }
        break;
      }

      case Property::VECTOR4:
      {
        const AnimatableProperty<Vector4>* property = static_cast<const AnimatableProperty<Vector4>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        if(entry.componentIndex == 0)
        {
          value = property->Get().x;
        }
        else if(entry.componentIndex == 1)
        {
          value = property->Get().y;
        }
        else if(entry.componentIndex == 2)
        {
          value = property->Get().z;
        }
        else if(entry.componentIndex == 3)
        {
          value = property->Get().w;
        }
        else
        {
          value = property->Get();
        }
        break;
      }

      case Property::MATRIX:
      {
        const AnimatableProperty<Matrix>* property = static_cast<const AnimatableProperty<Matrix>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        value = property->Get();
        break;
      }

      case Property::MATRIX3:
      {
        const AnimatableProperty<Matrix3>* property = static_cast<const AnimatableProperty<Matrix3>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        value = property->Get();
        break;
      }

      case Property::ROTATION:
      {
        const AnimatableProperty<Quaternion>* property = static_cast<const AnimatableProperty<Quaternion>*>(entry.GetSceneGraphProperty());
        DALI_ASSERT_DEBUG(property);

        value = property->Get();
        break;
      }

      default:
      {
        // unreachable code due to higher level logic
      }
    } // switch(type)
  } // if animatable

  return value;
}

// Property Update Batching

Property::Value Object::GetFullCurrentPropertyValue(const PropertyMetadata& entry) const
{
  // Only called from SetSceneGraphProperty() when entry.componentIndex >= 0, i.e. only
  // for the VECTOR2/3/4 component properties the type system allows to have components
  // (see AddAnimatablePropertyComponent) - such an entry is always animatable, so there is
  // no non-animatable branch here.
  Property::Value value;

  switch(entry.GetType())
  {
    case Property::VECTOR2:
    {
      const SceneGraph::AnimatableProperty<Vector2>* property = static_cast<const SceneGraph::AnimatableProperty<Vector2>*>(entry.GetSceneGraphProperty());
      DALI_ASSERT_DEBUG(property);
      // Always return full value, ignoring componentIndex
      value = property->Get();
      break;
    }

    case Property::VECTOR3:
    {
      const SceneGraph::AnimatableProperty<Vector3>* property = static_cast<const SceneGraph::AnimatableProperty<Vector3>*>(entry.GetSceneGraphProperty());
      DALI_ASSERT_DEBUG(property);
      // Always return full value, ignoring componentIndex
      value = property->Get();
      break;
    }

    case Property::VECTOR4:
    {
      const SceneGraph::AnimatableProperty<Vector4>* property = static_cast<const SceneGraph::AnimatableProperty<Vector4>*>(entry.GetSceneGraphProperty());
      DALI_ASSERT_DEBUG(property);
      // Always return full value, ignoring componentIndex
      value = property->Get();
      break;
    }

    default:
    {
      // Every type that can carry a componentIndex >= 0 is handled above.
      DALI_ASSERT_DEBUG(false && "GetFullCurrentPropertyValue: invalid property type");
    }
  } // switch(type)

  return value;
}

PropertyBatch* Object::GetOrCreateBatch()
{
  if(mPropertyBatch == nullptr)
  {
    auto& freeList = GetThreadLocalBatchFreeList();
    mPropertyBatch = freeList.Pop();
    if(mPropertyBatch == nullptr)
    {
      mPropertyBatch = new PropertyBatch(); // Fallback to heap allocation
    }

    // This Object just became active this frame -- link it onto the
    // thread-local dirty list exactly once.
    LinkIntoDirtyList(this);
  }
  return mPropertyBatch;
}

void Object::FlushPropertyBatchLocked(ThreadLocalDirtyList& list)
{
  // NOTE: relies on GetOrCreateBatch() never being linked into the dirty list without an
  // Add() immediately following (true today, its only call site) -- an empty-but-linked
  // batch would fail the !IsEmpty() check below and never be unlinked, stranding it in the
  // dirty list forever.
  if(mPropertyBatch != nullptr && !mPropertyBatch->IsEmpty())
  {
    DALI_ASSERT_DEBUG(mUpdateObject && "FlushPropertyBatchLocked: mUpdateObject is null");

    FlushPropertyBatchMessage(GetEventThreadServices(), *mUpdateObject, *mPropertyBatch);

    UnlinkFromDirtyListLocked(this, list);
    mPropertyBatch->Clear(); // frees MATRIX/MATRIX3 heap values, resets count
    GetThreadLocalBatchFreeList().Push(mPropertyBatch);
    mPropertyBatch = nullptr; // Object back to 8 bytes idle
  }
}

void Object::ReleasePendingPropertyBatch()
{
  // Called from ~Object(). Safe to call even if mPropertyBatch is already
  // null (nothing pending).
  if(mPropertyBatch == nullptr)
  {
    return;
  }

  if(EventThreadServices::IsEventThread())
  {
    // Same-thread case: the list we need is this thread's own. No message
    // is sent for a destroyed Object's batched properties -- just unlink
    // and return the buffer to the free-list.
    auto&                       list = GetThreadLocalDirtyList();
    std::lock_guard<std::mutex> lock(list.mutex);
    UnlinkFromDirtyListLocked(this, list);
    mPropertyBatch->Clear();
    GetThreadLocalBatchFreeList().Push(mPropertyBatch);
    mPropertyBatch = nullptr;
    return;
  }

  // Cross-thread case: mPropertyBatch->mOwningList points directly at the
  // owning thread's dirty list, so we can lock and unlink from the correct
  // list without needing any kind of registry or thread-id lookup.
  {
    std::lock_guard<std::mutex> lock(mPropertyBatch->mOwningList->mutex);
    UnlinkFromDirtyListLocked(this, *mPropertyBatch->mOwningList);
  }

  // The free-list is also thread_local and not safely reachable from a
  // different thread, so the batch is freed outright here instead of being
  // recycled.
  mPropertyBatch->Clear();
  delete mPropertyBatch;
  mPropertyBatch = nullptr;
}

void Object::SetSceneGraphProperty(Property::Index index, const PropertyMetadata& entry, const Property::Value& value)
{
  // Instead of sending BakeMessage immediately, add to batch.
  // entry.GetSceneGraphProperty() is the coalescing key, not `index`
  PropertyBatch* batch = GetOrCreateBatch();

  // Find() does the one O(count) scan this call needs (count is almost
  // always 4): its result tells us both whether GetFullCurrentPropertyValue()
  // is worth fetching (only when seeding a brand-new entry from a single
  // component) and, if an entry already exists, hands it straight to Add()
  // below so Add() doesn't have to repeat the scan.
  const SceneGraph::PropertyBase* sceneGraphProperty = entry.GetSceneGraphProperty();
  PropertyBatchEntry*             existing           = batch->Find(sceneGraphProperty);

  Property::Value currentValue;
  if(entry.componentIndex >= 0 && existing == nullptr)
  {
    currentValue = GetFullCurrentPropertyValue(entry);
  }

  batch->Add(index, entry.componentIndex, entry.GetType(), sceneGraphProperty, value, currentValue, existing);
}

} // namespace Internal

} //namespace DALI_NAMESPACE
