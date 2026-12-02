#ifndef DALI_QUERY_INTERFACE_H
#define DALI_QUERY_INTERFACE_H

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
#include <type_traits>

// INTERNAL INCLUDES
#include <dali/public-api/object/base-handle.h>
#include <dali/public-api/object/query-interface-types.h>

namespace DALI_NAMESPACE
{
/**
 * @addtogroup dali_core_object
 * @{
 */

template<class I>
class InterfacePtr;

/// @cond internal
/**
 * @brief Grants InterfacePtr access to the reference type used for all interfaces.
 *
 * @SINCE_3_0.3
 */
class InterfacePtrAccess final
{
  template<class I>
  friend class InterfacePtr;

  explicit InterfacePtrAccess() = delete;

  class InterfaceReference;
};

/**
 * @brief Stores the owner and adjusted interface pointer for InterfacePtr.
 *
 * @SINCE_3_0.3
 * @note InterfacePtr embeds this value in client code. Its ABI requires exactly
 *       two members, BaseHandle mOwner followed by void* mInterface.
 */
class DALI_CORE_API InterfacePtrAccess::InterfaceReference
{
public:
  /**
   * @brief Creates an empty reference.
   */
  InterfaceReference() noexcept;

  /**
   * @brief Retains the owner during lookup and keeps it only on success.
   *
   * @param[in] owner The handle to query
   * @param[in] id The generated interface identifier
   */
  InterfaceReference(const BaseHandle& owner, const uint8_t (&id)[16]);

  /**
   * @brief Copies the interface pointer and retains its owner.
   *
   * @param[in] other The reference to copy
   */
  InterfaceReference(const InterfaceReference& other);

  /**
   * @brief Transfers the interface pointer and its owner reference.
   *
   * @param[in,out] other The source reference, which is empty on return
   */
  InterfaceReference(InterfaceReference&& other) noexcept;

  /**
   * @brief Releases the retained owner.
   */
  ~InterfaceReference();

  /**
   * @brief Replaces this reference and releases its previous owner.
   *
   * @param[in] other The reference to assign
   * @return A reference to this object
   */
  InterfaceReference& operator=(InterfaceReference other) noexcept;

  /**
   * @brief Gets the interface pointer without retaining the owner again.
   *
   * @return The borrowed interface pointer, or nullptr if empty
   */
  void* Get() const noexcept;

  /**
   * @brief Gets the interface pointer for dereferencing.
   *
   * @pre The reference must contain an interface. An empty reference raises a DALi assertion.
   * @return The borrowed interface pointer
   */
  void* GetChecked() const;

  /**
   * @brief Gets the handle retained by this reference.
   *
   * @return A reference to the stored handle, which may be empty
   */
  const BaseHandle& GetOwner() const noexcept;

  /**
   * @brief Clears the borrowed pointer and releases the retained owner.
   */
  void Reset();

private:
  BaseHandle mOwner;              ///< Keeps the implementing object alive.
  void*      mInterface{nullptr}; ///< Borrowed pointer to the interface subobject, or nullptr.
};

/// @endcond

template<class I>
InterfacePtr<I> QueryInterface(const BaseHandle& owner);

/**
 * @brief Retains a DALi object together with one of its query interfaces.
 *
 * Copying adds an owner reference. Moving transfers that reference and empties
 * the source. Resetting or destroying the last owner reference allows the object
 * to be destroyed. No separate AddRef/Release calls are needed on the interface.
 * Keeping this wrapper inside its own owner creates a reference cycle.
 * Object access and release follow DALi's thread requirements.
 *
 * @SINCE_3_0.3
 * @tparam I The query interface type, optionally const
 * @see QueryInterface
 */
template<class I>
class InterfacePtr
{
public:
  /**
   * @brief Creates an empty wrapper without retaining an object.
   *
   * @SINCE_3_0.3
   */
  InterfacePtr() noexcept = default;

  /**
   * @brief Copies an interface and retains its owner.
   *
   * @SINCE_3_0.3
   * @param[in] other The wrapper to copy, which may be empty
   */
  InterfacePtr(const InterfacePtr& other) = default;

  /**
   * @brief Transfers an interface and its owner reference.
   *
   * @SINCE_3_0.3
   * @param[in,out] other The source wrapper, which is empty on return
   */
  InterfacePtr(InterfacePtr&& other) noexcept = default;

  /**
   * @brief Releases this wrapper's owner reference.
   *
   * @SINCE_3_0.3
   */
  ~InterfacePtr() = default;

  /**
   * @brief Replaces this interface with a retained copy of another.
   *
   * @SINCE_3_0.3
   * @param[in] other The wrapper to copy, which may be this wrapper
   * @return A reference to this wrapper
   */
  InterfacePtr& operator=(const InterfacePtr& other) = default;

  /**
   * @brief Transfers another interface, releasing the previous owner reference.
   *
   * @SINCE_3_0.3
   * @param[in,out] other The source wrapper, which is empty on return except after self-assignment
   * @return A reference to this wrapper
   */
  InterfacePtr& operator=(InterfacePtr&& other) noexcept = default;

  /**
   * @brief Tests whether this wrapper contains an interface.
   *
   * @SINCE_3_0.3
   * @return True if interface methods may be called
   */
  explicit operator bool() const noexcept
  {
    return Get() != nullptr;
  }

  /**
   * @brief Gets the borrowed interface pointer without adding an owner reference.
   *
   * @SINCE_3_0.3
   * @return The interface pointer, or nullptr for an empty wrapper
   * @note Do not delete the pointer or retain it beyond the owning object's
   *       lifetime. Keep an InterfacePtr to retain the object.
   */
  I* Get() const noexcept
  {
    return static_cast<I*>(mReference.Get());
  }

  /**
   * @brief Accesses interface methods through a borrowed pointer.
   *
   * @SINCE_3_0.3
   * @pre The wrapper must contain an interface. An empty wrapper raises a DALi assertion.
   * @return The interface pointer
   */
  I* operator->() const
  {
    return static_cast<I*>(mReference.GetChecked());
  }

  /**
   * @brief Accesses the interface through a borrowed reference.
   *
   * @SINCE_3_0.3
   * @pre The wrapper must contain an interface. An empty wrapper raises a DALi assertion.
   * @return A reference valid while the owning object remains alive
   */
  I& operator*() const
  {
    return *operator->();
  }

  /**
   * @brief Copies the handle that owns the interface implementation.
   *
   * @SINCE_3_0.3
   * @return A handle retaining the same object, or an empty handle
   */
  BaseHandle GetOwner() const
  {
    return mReference.GetOwner();
  }

  /**
   * @brief Clears the interface pointer and releases this wrapper's owner reference.
   *
   * @SINCE_3_0.3
   * @note Other handles or InterfacePtr instances may still retain the object.
   */
  void Reset()
  {
    mReference.Reset();
  }

  /**
   * @brief Queries another interface on the same owning object.
   *
   * @SINCE_3_0.3
   * @tparam Other The requested query interface type, optionally const
   * @return A separately owning result, or an empty wrapper if unsupported
   * @see QueryInterface
   */
  template<class Other>
  InterfacePtr<Other> As() const
  {
    return QueryInterface<Other>(mReference.GetOwner());
  }

private:
  template<class Other>
  friend InterfacePtr<Other> QueryInterface(const BaseHandle&);

  InterfacePtr(const BaseHandle& owner, const uint8_t (&id)[16])
  : mReference(owner, id)
  {
  }

  /// @cond internal
  /**
   * @brief Holds the generated UUID in RFC byte order.
   */
  struct InterfaceId
  {
    uint8_t bytes[16];
  };

  /**
   * @brief Supplies the generated UUID for the unqualified interface type.
   *
   * @return The UUID defined by the generated specialization
   */
  static constexpr InterfaceId GetInterfaceId()
  {
    static_assert(!std::is_same_v<I, I>, "QueryInterface requires a generated DALI_QUERY_INTERFACE contract");
    return {};
  }

  InterfacePtrAccess::InterfaceReference mReference;
  /// @endcond
};

/**
 * @brief Queries an existing DALi object's query interface and retains its owner.
 *
 * The interface must have generated metadata and the implementation's generated
 * registrations must be linked into a loaded module. This lookup is independent
 * of TypeRegistry and does not create an object. A successful result keeps the
 * implementation alive even after the input handle is reset. Use a const I to
 * restrict calls through the returned interface to const methods.
 *
 * @SINCE_3_0.3
 * @tparam I The requested query interface type, optionally const
 * @param[in] owner The owning handle, which may be empty
 * @return An owning interface wrapper, or an empty, non-owning wrapper if the
 *         handle is empty, the interface is unsupported or providers are ambiguous
 * @note Unmarked interface types are rejected at compile time. Calls follow the
 *       object's existing DALi thread rules. Providers must remain loaded while their
 *       interfaces or objects are in use.
 */
template<class I>
InterfacePtr<I> QueryInterface(const BaseHandle& owner)
{
  using Interface = std::remove_const_t<I>;
  return InterfacePtr<I>(owner, InterfacePtr<Interface>::GetInterfaceId().bytes);
}

/**
 * @}
 */
} // namespace DALI_NAMESPACE

#endif // DALI_QUERY_INTERFACE_H
