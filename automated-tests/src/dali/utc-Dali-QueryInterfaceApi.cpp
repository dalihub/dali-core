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
#include <dali/public-api/dali-core.h>
#include "dali-test-suite-utils/dali-test-suite-utils.h"

namespace
{
class DALI_QUERY_INTERFACE IUnsupported
{
public:
  virtual void Run() = 0;

protected:
  ~IUnsupported() = default;
};
} // namespace

namespace DALI_NAMESPACE
{
// Stand in for the generated specialization for this API-only test.
template<>
inline constexpr auto InterfacePtr<IUnsupported>::GetInterfaceId() -> InterfaceId
{
  return {};
}
} // namespace DALI_NAMESPACE

using namespace Dali;

void utc_dali_query_interface_api_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_query_interface_api_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliQueryInterfaceApiUnsupportedOwner(void)
{
  TestApplication application;
  auto            actor = Actor::New();
  const auto      refs  = actor.GetBaseObject().ReferenceCount();

  auto result = QueryInterface<IUnsupported>(actor);
  DALI_TEST_CHECK(!result);
  DALI_TEST_CHECK(!result.GetOwner());
  DALI_TEST_CHECK(!result.As<const IUnsupported>());
  DALI_TEST_CHECK(!QueryInterface<const IUnsupported>(BaseHandle{}));
  DALI_TEST_EQUALS(actor.GetBaseObject().ReferenceCount(), refs, TEST_LOCATION);
  END_TEST;
}

int UtcDaliQueryInterfaceApiEmptyValueSemantics(void)
{
  static_assert(sizeof(InterfacePtr<IUnsupported>) == sizeof(BaseHandle) + sizeof(void*));
  static_assert(alignof(InterfacePtr<IUnsupported>) == alignof(BaseHandle));
  InterfacePtr<IUnsupported> empty;
  auto                       copy(empty);
  auto                       moved(std::move(copy));
  copy  = empty;
  empty = std::move(moved);
  std::swap(copy, empty);
  copy.Reset();
  DALI_TEST_CHECK(!copy && !empty && !moved);
  DALI_TEST_CHECK(copy.Get() == nullptr);
  DALI_TEST_CHECK(!empty.GetOwner());
  DALI_TEST_ASSERTION(empty->Run(), "InterfacePtr is empty");
  DALI_TEST_ASSERTION((*empty).Run(), "InterfacePtr is empty");
  END_TEST;
}
