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
#include <dali/public-api/object/query-interface.h>

// EXTERNAL INCLUDES
#include <utility>

namespace DALI_NAMESPACE
{
namespace
{
void* ResolveInterface(const BaseHandle&, const uint8_t (&)[16])
{
  // No providers are available until interface registration is enabled.
  return nullptr;
}
} // namespace

InterfacePtrAccess::InterfaceReference::InterfaceReference() noexcept = default;

InterfacePtrAccess::InterfaceReference::InterfaceReference(const BaseHandle& owner, const uint8_t (&id)[16])
: mOwner(owner),
  mInterface(ResolveInterface(mOwner, id))
{
  if(!mInterface)
  {
    mOwner.Reset();
  }
}

InterfacePtrAccess::InterfaceReference::InterfaceReference(const InterfaceReference& other) = default;

InterfacePtrAccess::InterfaceReference::InterfaceReference(InterfaceReference&& other) noexcept
: mOwner(std::move(other.mOwner)),
  mInterface(std::exchange(other.mInterface, nullptr))
{
}

InterfacePtrAccess::InterfaceReference::~InterfaceReference() = default;

InterfacePtrAccess::InterfaceReference& InterfacePtrAccess::InterfaceReference::operator=(InterfaceReference other) noexcept
{
  std::swap(mOwner, other.mOwner);
  std::swap(mInterface, other.mInterface);
  return *this;
}

void* InterfacePtrAccess::InterfaceReference::Get() const noexcept
{
  return mInterface;
}

void* InterfacePtrAccess::InterfaceReference::GetChecked() const
{
  DALI_ASSERT_ALWAYS(mInterface && "InterfacePtr is empty");
  return mInterface;
}

const BaseHandle& InterfacePtrAccess::InterfaceReference::GetOwner() const noexcept
{
  return mOwner;
}

void InterfacePtrAccess::InterfaceReference::Reset()
{
  mInterface = nullptr;
  mOwner.Reset();
}

} // namespace DALI_NAMESPACE
