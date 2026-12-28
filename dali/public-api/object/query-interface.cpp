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
#include <algorithm>
#include <array>
#include <memory>
#include <mutex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

// INTERNAL INCLUDES
#include <dali/integration-api/debug.h>
#include <dali/integration-api/interface-registration.h>
#include <dali/internal/event/actors/custom-actor-internal.h>

namespace DALI_NAMESPACE
{
namespace
{
using ObjectResolver      = Integration::InterfaceRegistration::ObjectResolver;
using CustomActorResolver = Integration::InterfaceRegistration::CustomActorResolver;
using InterfaceId         = std::array<uint8_t, 16>;

InterfaceId MakeId(const uint8_t (&bytes)[16])
{
  InterfaceId id;
  std::copy_n(bytes, id.size(), id.begin());
  return id;
}

struct IdHash
{
  size_t operator()(const InterfaceId& id) const noexcept
  {
    // InterfaceId is already hashed values by UUID generator.
    // XOR folding is enough to generate a hash value for unordered_map.
    static_assert(InterfaceId{}.size() % sizeof(size_t) == 0u,
                  "InterfaceId size must be a multiple of sizeof(size_t)");

    size_t result = 0u;

    for(size_t i = 0u; i < id.size(); i += sizeof(size_t))
    {
      size_t value;
      std::memcpy(&value, id.data() + i, sizeof(size_t));
      result ^= value;
    }

    return result;
  }
};

struct Resolvers
{
  std::vector<ObjectResolver>      objects;
  std::vector<CustomActorResolver> implementations;
};

struct Registry
{
  std::mutex                                                                mutex;
  std::unordered_map<InterfaceId, std::shared_ptr<const Resolvers>, IdHash> resolvers;
};

Registry& GetRegistry()
{
  // Deliberately process-lived: generated static registrations in other DSOs
  // may be destroyed after core's own static destructors have run.
  static Registry* registry = new Registry;
  return *registry;
}

// Multiple registrations may resolve to the same subobject. Treat distinct
// matches as ambiguous, including matches on both an actor and its Impl.
template<typename Resolver, typename Target>
bool Resolve(const std::vector<Resolver>& resolvers, Target& target, void*& result)
{
  for(auto resolver : resolvers)
  {
    void* candidate = resolver(target);
    if(candidate && result && candidate != result) return false;
    if(candidate) result = candidate;
  }
  return true;
}

/**
 * @brief Resolves one interface subobject while the caller retains its owner.
 *
 * @param[in] owner The handle retaining the implementing object
 * @param[in] id The generated UUID in RFC byte order
 * @return A borrowed pointer, or nullptr for an empty handle, no match or conflicting matches
 */
void* ResolveInterface(const BaseHandle& owner, const uint8_t (&id)[16])
{
  if(!owner) return nullptr;
  auto& object = const_cast<BaseObject&>(owner.GetBaseObject());
  // Internal::CustomActor is final. Its Impl lives as long as the owner.
  const bool custom = typeid(object) == typeid(Internal::CustomActor);
  // Keep a stable snapshot while calling resolvers outside the registry lock.
  std::shared_ptr<const Resolvers> resolvers;
  {
    auto&                       registry = GetRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);
    auto                        found = registry.resolvers.find(MakeId(id));
    if(found == registry.resolvers.end()) return nullptr;
    resolvers = found->second;
  }
  void* result = nullptr;
  if(!Resolve(resolvers->objects, object, result) ||
     (custom && !Resolve(resolvers->implementations, static_cast<Internal::CustomActor&>(object).GetImplementation(), result)))
  {
    DALI_LOG_ERROR("Conflicting QueryInterface matches for %02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x\n",
                   id[0], id[1], id[2], id[3], id[4], id[5], id[6], id[7], id[8], id[9], id[10], id[11], id[12], id[13], id[14], id[15]);
    return nullptr;
  }
  return result;
}

template<typename Resolver>
void RemoveResolver(std::vector<Resolver>& entries, Resolver resolver)
{
  auto entry = std::find(entries.begin(), entries.end(), resolver);
  if(entry != entries.end()) entries.erase(entry);
}

} // namespace

struct Integration::InterfaceRegistration::Impl
{
  Impl(const uint8_t (&bytes)[16], ObjectResolver objectResolver, CustomActorResolver customResolver)
  : id(MakeId(bytes)),
    object(objectResolver),
    implementation(customResolver)
  {
    DALI_ASSERT_ALWAYS(object || implementation);
    auto&                       registry = GetRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);
    auto                        found   = registry.resolvers.find(id);
    auto                        entries = found == registry.resolvers.end() ? std::make_shared<Resolvers>() : std::make_shared<Resolvers>(*found->second);
    if(object)
    {
      entries->objects.push_back(object);
    }
    else
    {
      entries->implementations.push_back(implementation);
    }
    registry.resolvers.insert_or_assign(id, std::move(entries));
  }

  InterfaceId         id;
  ObjectResolver      object;
  CustomActorResolver implementation;
};

Integration::InterfaceRegistration::InterfaceRegistration(const uint8_t (&id)[16], ObjectResolver resolver)
: mImpl(new Impl(id, resolver, nullptr))
{
}

Integration::InterfaceRegistration::InterfaceRegistration(const uint8_t (&id)[16], CustomActorResolver resolver)
: mImpl(new Impl(id, nullptr, resolver))
{
}

Integration::InterfaceRegistration::~InterfaceRegistration()
{
  auto&                       registry = GetRegistry();
  std::lock_guard<std::mutex> lock(registry.mutex);
  auto                        found = registry.resolvers.find(mImpl->id);
  if(found != registry.resolvers.end())
  {
    const auto& current = *found->second;
    if(current.objects.size() + current.implementations.size() == 1u)
    {
      registry.resolvers.erase(found);
    }
    else
    {
      auto entries = std::make_shared<Resolvers>(current);
      if(mImpl->object)
      {
        RemoveResolver(entries->objects, mImpl->object);
      }
      else
      {
        RemoveResolver(entries->implementations, mImpl->implementation);
      }
      found->second = std::move(entries);
    }
  }
  delete mImpl;
}

InterfacePtrAccess::InterfaceReference::InterfaceReference() noexcept
{
}

InterfacePtrAccess::InterfaceReference::InterfaceReference(const BaseHandle& owner, const uint8_t (&id)[16])
: mOwner(),
  mInterface(ResolveInterface(owner, id))
{
  if(DALI_LIKELY(mInterface))
  {
    mOwner = owner;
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
