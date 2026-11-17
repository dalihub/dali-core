#ifndef DALI_INTERFACE_REGISTRATION_H
#define DALI_INTERFACE_REGISTRATION_H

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
#include <cstdint>

// INTERNAL INCLUDES
#include <dali/public-api/common/dali-common.h>

namespace DALI_NAMESPACE
{
class BaseObject;
class CustomActorImpl;

namespace Integration
{
/**
 * @brief Registers a generated interface resolver in the shared core registry.
 *
 * Generated module-scope objects register on construction and unregister on
 * destruction. Providers must remain loaded while queries or objects use their
 * implementations. Concurrent module unloading is unsupported. Applications
 * should use the SDK generator instead of maintaining registrations manually.
 */
class DALI_CORE_API InterfaceRegistration
{
public:
  /**
   * @brief Casts a candidate object to an adjusted interface pointer.
   *
   * @param[in] object The candidate retained by the querying owner
   * @return A borrowed interface pointer, or nullptr if the type does not match
   * @note A resolver must not mutate the object or change its reference count.
   */
  using ObjectResolver = void* (*)(BaseObject & object);

  /**
   * @brief Casts a custom actor's implementation to an adjusted interface pointer.
   */
  using CustomActorResolver = void* (*)(CustomActorImpl & implementation);

  /**
   * @brief Registers a resolver for a generated interface identifier.
   *
   * @param[in] id The 16 UUID bytes in RFC order, copied by this registration
   * @param[in] resolver The non-null generated cast function
   */
  InterfaceRegistration(const uint8_t (&id)[16], ObjectResolver resolver);

  /**
   * @brief Registers a resolver for custom actor implementations.
   *
   * @param[in] id The 16 UUID bytes in RFC order, copied by this registration
   * @param[in] resolver The non-null generated cast function
   */
  InterfaceRegistration(const uint8_t (&id)[16], CustomActorResolver resolver);

  /**
   * @brief Unregisters this resolver without releasing any component objects.
   */
  ~InterfaceRegistration();

  /**
   * @brief Registrations cannot be copied.
   */
  InterfaceRegistration(const InterfaceRegistration&) = delete;

  /**
   * @brief Registrations cannot be assigned.
   */
  InterfaceRegistration& operator=(const InterfaceRegistration&) = delete;

private:
  struct Impl;
  Impl* mImpl;
};

} // namespace Integration
} // namespace DALI_NAMESPACE
#endif // DALI_INTERFACE_REGISTRATION_H
