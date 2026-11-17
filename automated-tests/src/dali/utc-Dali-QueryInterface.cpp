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
// EXTERNAL INCLUDES
#include <utility>

// INTERNAL INCLUDES
#include <dali/integration-api/interface-registration.h>
#include <dali/public-api/dali-core.h>
#include "dali-test-suite-utils/dali-test-suite-utils.h"
#include "query-interface-test.h"

using namespace Dali;
using namespace QueryInterfaceTest;

namespace
{
// A private ID lets this test control registration lifetimes independently
// of the generated providers linked into the test runner.
constexpr uint8_t PROBE_ID[16] = {0xa5};
struct Probe
{
};

struct ProbeObject : BaseObject
{
  Probe first;
  Probe second;
};
} // namespace

namespace DALI_NAMESPACE
{
template<>
inline constexpr auto InterfacePtr<Probe>::GetInterfaceId() -> InterfaceId
{
  return {{PROBE_ID[0]}};
}
} // namespace DALI_NAMESPACE

void utc_dali_query_interface_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_query_interface_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliQueryInterfaceEmptyAndUnsupported(void)
{
  TestApplication application;
  DALI_TEST_CHECK(!QueryInterface<IValue>(BaseHandle()));
  auto       actor = Actor::New();
  const auto refs  = actor.GetBaseObject().ReferenceCount();
  DALI_TEST_CHECK(!QueryInterface<IValue>(actor));
  DALI_TEST_EQUALS(actor.GetBaseObject().ReferenceCount(), refs, TEST_LOCATION);
  END_TEST;
}

int UtcDaliQueryInterfaceRegistrationLifetimeAndConflict(void)
{
  TestApplication application;
  auto*           probe = new ProbeObject;
  BaseHandle      owner(probe);
  const auto      refs  = probe->ReferenceCount();
  auto            first = [](BaseObject& object) -> void*
  { return &static_cast<ProbeObject&>(object).first; };
  auto second = [](BaseObject& object) -> void*
  { return &static_cast<ProbeObject&>(object).second; };

  DALI_TEST_CHECK(!QueryInterface<Probe>(owner));
  {
    Integration::InterfaceRegistration provider(PROBE_ID, first);
    {
      Integration::InterfaceRegistration duplicate(PROBE_ID, first);
      DALI_TEST_CHECK(QueryInterface<Probe>(owner).Get() == &probe->first);
    }
    {
      Integration::InterfaceRegistration conflicting(PROBE_ID, second);
      DALI_TEST_CHECK(!QueryInterface<Probe>(owner));
      DALI_TEST_EQUALS(probe->ReferenceCount(), refs, TEST_LOCATION);
    }
    DALI_TEST_CHECK(QueryInterface<Probe>(owner).Get() == &probe->first);
  }
  DALI_TEST_CHECK(!QueryInterface<Probe>(owner));
  DALI_TEST_EQUALS(probe->ReferenceCount(), refs, TEST_LOCATION);
  END_TEST;
}

int UtcDaliQueryInterfaceAbstractProvider(void)
{
  class ApplicationComponent final : public AbstractComponent
  {
  public:
    void SetValue(int value) override
    {
      mValue = value;
    }
    int GetValue() const override
    {
      return mValue;
    }

  private:
    int mValue{0};
  };

  TestApplication application;
  BaseHandle      object(new ApplicationComponent);
  auto            value = QueryInterface<IValue>(object);
  DALI_TEST_CHECK(value);
  value->SetValue(23);
  DALI_TEST_EQUALS(value->GetValue(), 23, TEST_LOCATION);
  END_TEST;
}

int UtcDaliQueryInterfaceDispatchAndIdentity(void)
{
  TestApplication application;
  BaseHandle      object(new DerivedComponent);
  auto            value = QueryInterface<IValue>(object);
  auto            reset = value.As<IReset>();
  DALI_TEST_CHECK(value && reset);
  value->SetValue(42);
  DALI_TEST_EQUALS((*value).GetValue(), 42, TEST_LOCATION);
  DALI_TEST_EQUALS(QueryInterface<const IValue>(object)->GetValue(), 42, TEST_LOCATION);
  DALI_TEST_CHECK(value.GetOwner() == reset.GetOwner());
  DALI_TEST_CHECK(static_cast<void*>(value.Get()) != static_cast<void*>(reset.Get()));
  DALI_TEST_CHECK(reset.As<IValue>().Get() == value.Get());
  reset->ResetValue();
  DALI_TEST_EQUALS(value->GetValue(), 0, TEST_LOCATION);
  END_TEST;
}

int UtcDaliQueryInterfaceCopyMoveAndAssignment(void)
{
  TestApplication application;
  BaseHandle      object(new Component);
  const auto      refs  = object.GetBaseObject().ReferenceCount();
  auto            first = QueryInterface<IValue>(object);
  auto            copy  = first;
  DALI_TEST_EQUALS(object.GetBaseObject().ReferenceCount(), refs + 2, TEST_LOCATION);
  auto moved = std::move(copy);
  DALI_TEST_CHECK(!copy && !copy.GetOwner());
  DALI_TEST_CHECK(moved.Get() == first.Get());
  InterfacePtr<IValue> assigned;
  assigned = first;
  DALI_TEST_EQUALS(object.GetBaseObject().ReferenceCount(), refs + 3, TEST_LOCATION);
  copy = std::move(assigned);
  DALI_TEST_CHECK(!assigned && !assigned.GetOwner());
  auto* self = &copy;
  copy       = *self;
  copy       = std::move(*self);
  DALI_TEST_CHECK(copy.Get() == first.Get());
  std::swap(copy, assigned);
  DALI_TEST_CHECK(!copy && assigned.Get() == first.Get());
  assigned.Reset();
  moved.Reset();
  first.Reset();
  DALI_TEST_EQUALS(object.GetBaseObject().ReferenceCount(), refs, TEST_LOCATION);
  END_TEST;
}

int UtcDaliQueryInterfaceAssignmentReleasesPreviousOwner(void)
{
  TestApplication application;
  unsigned        firstDestroyed  = 0;
  unsigned        secondDestroyed = 0;
  unsigned        thirdDestroyed  = 0;
  auto            first           = QueryInterface<IValue>(BaseHandle(new Component(&firstDestroyed)));
  auto            second          = QueryInterface<IValue>(BaseHandle(new Component(&secondDestroyed)));
  auto            third           = QueryInterface<IValue>(BaseHandle(new Component(&thirdDestroyed)));
  DALI_TEST_CHECK(first && second && third);

  second->SetValue(17);
  first = second;
  DALI_TEST_EQUALS(firstDestroyed, 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(first->GetValue(), 17, TEST_LOCATION);
  first.Reset();
  DALI_TEST_EQUALS(secondDestroyed, 0u, TEST_LOCATION);

  third->SetValue(29);
  second = std::move(third);
  DALI_TEST_EQUALS(secondDestroyed, 1u, TEST_LOCATION);
  DALI_TEST_CHECK(!third && !third.GetOwner());
  DALI_TEST_EQUALS(second->GetValue(), 29, TEST_LOCATION);
  second.Reset();
  DALI_TEST_EQUALS(thirdDestroyed, 1u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliQueryInterfaceRetainsOwner(void)
{
  TestApplication application;
  unsigned        destroyed = 0;
  BaseHandle      object(new Component(&destroyed));
  WeakHandleBase  weak(object);
  auto            value = QueryInterface<IValue>(object);
  auto            reset = value.As<IReset>();
  object.Reset();
  value->SetValue(73);
  DALI_TEST_EQUALS(value->GetValue(), 73, TEST_LOCATION);
  value.Reset();
  DALI_TEST_CHECK(weak.GetBaseHandle());
  DALI_TEST_EQUALS(destroyed, 0u, TEST_LOCATION);
  reset->ResetValue();
  reset.Reset();
  DALI_TEST_CHECK(!weak.GetBaseHandle());
  DALI_TEST_EQUALS(destroyed, 1u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliQueryInterfaceOwnedCustomImplementation(void)
{
  TestApplication application;
  unsigned        destroyed = 0;
  CustomActor     actor(*new CustomComponent(destroyed));
  WeakHandleBase  weak(actor);
  auto            value = QueryInterface<IValue>(actor);
  DALI_TEST_CHECK(value && value.GetOwner() == actor);
  DALI_TEST_CHECK(!value.As<IReset>());
  actor.Reset();
  value->SetValue(91);
  DALI_TEST_EQUALS(value->GetValue(), 91, TEST_LOCATION);
  DALI_TEST_CHECK(weak.GetBaseHandle());
  DALI_TEST_EQUALS(destroyed, 0u, TEST_LOCATION);
  value.Reset();
  DALI_TEST_CHECK(!weak.GetBaseHandle());
  DALI_TEST_EQUALS(destroyed, 1u, TEST_LOCATION);
  END_TEST;
}
