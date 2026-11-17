#pragma once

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
#include <dali/public-api/actors/custom-actor-impl.h>
#include <dali/public-api/actors/custom-actor.h>
#include <dali/public-api/object/base-object.h>
#include <dali/public-api/object/query-interface-types.h>

namespace QueryInterfaceTest
{
/**
 * @brief Test-only contract; no platform interface is required by these UTCs.
 */
class DALI_QUERY_INTERFACE IValue
{
public:
  virtual void SetValue(int value) = 0;
  virtual int  GetValue() const    = 0;

protected:
  ~IValue() = default;
};

/**
 * @brief Independent contract used to check adjusted interface pointers.
 */
class DALI_QUERY_INTERFACE IReset
{
public:
  virtual void ResetValue() = 0;

protected:
  ~IReset() = default;
};

/**
 * @brief The concrete subclass is defined outside the scanned headers.
 */
class AbstractComponent : public Dali::BaseObject, public IValue
{
};

/**
 * @brief Implements two generated interfaces on an ordinary BaseObject.
 */
class Component : public Dali::BaseObject, public IValue, public IReset
{
public:
  explicit Component(unsigned* destroyed = nullptr)
  : mDestroyed(destroyed)
  {
  }
  ~Component() override
  {
    if(mDestroyed) ++*mDestroyed;
  }
  void SetValue(int value) override
  {
    mValue = value;
  }
  int GetValue() const override
  {
    return mValue;
  }
  void ResetValue() override
  {
    mValue = 0;
  }

private:
  int       mValue{0};
  unsigned* mDestroyed;
};

/**
 * @brief Inherited providers must resolve to the same interface subobject.
 */
class DerivedComponent : public Component
{
public:
  using Component::Component;
};

/**
 * @brief Exercises forwarding from an actor owner to its owned custom Impl.
 */
class CustomComponent : public Dali::CustomActorImpl, public IValue
{
public:
  explicit CustomComponent(unsigned& destroyed)
  : mDestroyed(destroyed)
  {
  }
  ~CustomComponent() override
  {
    ++mDestroyed;
  }
  void SetValue(int value) override
  {
    mValue = value;
  }
  int GetValue() const override
  {
    return mValue;
  }
  void OnSceneConnection(int32_t) override
  {
  }
  void OnSceneDisconnection() override
  {
  }
  void OnChildAdd(Dali::Actor&) override
  {
  }
  void OnChildRemove(Dali::Actor&) override
  {
  }
  void OnSizeSet(const Dali::Vector3&) override
  {
  }
  void OnSizeAnimation(Dali::Animation&, const Dali::Vector3&) override
  {
  }
  void GetOffScreenRenderTasks(Dali::Vector<Dali::RenderTask>&, bool) override
  {
  }

private:
  int       mValue{0};
  unsigned& mDestroyed;
};

} // namespace QueryInterfaceTest

#ifndef DALI_QUERY_INTERFACE_GENERATOR
#include "query-interface-test.generated.h"
#endif
