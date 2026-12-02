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

#include <dali-test-suite-utils.h>
#include <dali/devel-api/object/type-registry-helper.h>
#include <dali/devel-api/object/type-registry.h>
#include <dali/internal/common/const-string.h>
#include <dali/internal/event/common/object-impl.h>
#include <dali/internal/event/common/type-info-impl.h>
#include <dali/public-api/dali-core.h>

using namespace Dali;

void utc_dali_internal_object_startup()
{
  test_return_value = TET_UNDEF;
}

void utc_dali_internal_object_cleanup()
{
  test_return_value = TET_PASS;
}

namespace
{
struct PropertyNameTestActor : public Actor
{
};
} // namespace

int UtcDaliInternalObjectGetPropertyNameConstString(void)
{
  TestApplication application;

  const Property::Index          registeredIndex = ANIMATABLE_PROPERTY_REGISTRATION_START_INDEX + 4100;
  TypeRegistration               registration(typeid(PropertyNameTestActor), typeid(Actor), nullptr);
  AnimatablePropertyRegistration propertyRegistration(registration, "registeredName", registeredIndex, 1.0f);

  TypeInfo actorType   = TypeRegistry::Get().GetTypeInfo(typeid(Actor));
  TypeInfo derivedType = TypeRegistry::Get().GetTypeInfo(typeid(PropertyNameTestActor));
  DALI_TEST_CHECK(actorType);
  DALI_TEST_CHECK(derivedType);

  Internal::TypeInfo& actorInfo   = GetImplementation(actorType);
  Internal::TypeInfo& derivedInfo = GetImplementation(derivedType);

  // A default property is read from its property table.
  DALI_TEST_CHECK(actorInfo.GetPropertyNameConstString(Actor::Property::SIZE) == Internal::ConstString("size"));

  // A registered property is read from the derived type's registration table.
  DALI_TEST_CHECK(derivedInfo.GetPropertyNameConstString(registeredIndex) == Internal::ConstString("registeredName"));

  // The derived type has no property table, so default names come from its base.
  DALI_TEST_CHECK(derivedInfo.GetPropertyNameConstString(Actor::Property::SIZE) == Internal::ConstString("size"));

  // An unknown default index misses the actor table and an unknown registered
  // index misses both registration tables.
  DALI_TEST_CHECK(actorInfo.GetPropertyNameConstString(DEFAULT_PROPERTY_MAX_COUNT - 1).GetStringView().empty());
  DALI_TEST_CHECK(derivedInfo.GetPropertyNameConstString(registeredIndex + 1).GetStringView().empty());

  Actor             actor  = Actor::New();
  Internal::Object& object = GetImplementation(actor);
  DALI_TEST_CHECK(object.GetPropertyNameConstString(Actor::Property::SIZE) == Internal::ConstString("size"));

  const Property::Index customIndex = actor.RegisterProperty("customName", 1.0f);
  DALI_TEST_CHECK(object.GetPropertyNameConstString(customIndex) == Internal::ConstString("customName"));
  DALI_TEST_CHECK(object.GetPropertyNameConstString(customIndex + 1).GetStringView().empty());

  END_TEST;
}
