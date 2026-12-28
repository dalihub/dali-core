#ifndef DALI_INTERNAL_ACTOR_PARENT_IMPL_H
#define DALI_INTERNAL_ACTOR_PARENT_IMPL_H
/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use actor file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

// INTERNAL INCLUDES
#include <dali/devel-api/actors/actor-devel.h>
#include <dali/internal/common/const-string.h>
#include <dali/internal/common/owner-pointer.h>
#include <dali/internal/event/actors/actor-declarations.h>
#include <dali/internal/event/actors/actor-parent.h>
#include <dali/internal/update/nodes/node-declarations.h>

// EXTERNAL INCLUDES
#include <string>

namespace DALI_NAMESPACE
{
namespace Internal
{
class Actor;
class ActorLanguageTable;

class ActorParentImpl : public ActorParent
{
public:
  /**
   * constructor
   * @param[in] owner The owning actor
   */
  ActorParentImpl(Actor& owner);

  /**
   * destructor
   */
  virtual ~ActorParentImpl();

  /**
   * Adds a child Actor to this ActorParent.
   * @pre The child actor is not the same as the parent actor.
   * @pre The child actor does not already have a parent.
   * @param [in] child The child.
   * @param [in] notify Emits notification if set to true. Default is true.
   * @post The child will be referenced by its parent.
   */
  void Add(Actor& child, bool notify = true) override;

  /**
   * Removes a child Actor from this ActorParent.
   * @param [in] child The child.
   * @param [in] notify Emits notification if set to true. Default is true.
   * @post The child will be unreferenced.
   * @note If notify is false, Add() method must be called after this method.
   */
  void Remove(Actor& child, bool notify = true) override;

  /**
   * @copydoc Dali::Internal::ActorParent::RemoveAll()
   */
  void RemoveAll() override;

  /**
   * Retrieve the number of children held by the actor.
   * @return The number of children
   */
  uint32_t GetChildCount() const override;

  /**
   * @copydoc Dali::Actor::GetChildAt
   */
  ActorPtr GetChildAt(uint32_t index) const override;

  /**
   * @copydoc Dali::Actor::FindChildByName
   */
  ActorPtr FindChildByName(const std::string_view& actorName) override;

  /**
   * @copydoc Dali::Actor::FindChildById
   */
  ActorPtr FindChildById(const uint32_t id) override;

  /**
   * Retrieve a reference to children.
   * @note Not for public use.
   * @return A reference to the container of children.
   * @note The internal container is lazily initialized so ensure you check the child count before using this method.
   */
  ActorContainer& GetChildrenInternal()
  {
    return *mChildren;
  }

  /**
   * @brief Unparent all the children
   */
  void UnparentChildren() override;

  /**
   * @brief Change the sibling order of the given child.
   *
   * @param[in] child The actor to change
   * @param[in] order The new order for the actor
   * @return true if order has been modified
   */
  void SetSiblingOrderOfChild(Actor& child, uint32_t order) override;

  /**
   * @brief Get the sibling order of the given actor.
   *
   * @param[in] child The actor to query
   * @return the order in the sibling array of the actor
   */
  uint32_t GetSiblingOrderOfChild(const Actor& child) const override;

  /**
   * @brief Raise the actor within the siblings list by one

   * @param[in] child The actor to move
   * @return true if order has been modified
   */
  void RaiseChild(Actor& child) override;

  /**
   * @brief Lower the actor within the siblings list by one

   * @param[in] child The actor to move
   * @return true if order has been modified
   */
  void LowerChild(Actor& child) override;

  /**
   * @brief Raise the actor to the top of the siblings list.
   *
   * @param[in] child The actor to move
   * @return true if order has been modified
   */
  void RaiseChildToTop(Actor& child) override;

  /**
   * @brief Lower the actor to the bottom of the siblings list.
   *
   * @param[in] child The actor to move
   * @return true if order has been modified
   */
  void LowerChildToBottom(Actor& child) override;

  /**
   * @brief Raise the actor above the target actor within the siblings list.
   *
   * @param[in] child The actor to move
   * @param[in] target The target actor
   * @return true if order has been modified
   */
  void RaiseChildAbove(Actor& child, Actor& target) override;

  /**
   * @brief Lower the actor below the target actor within the siblings list.
   *
   * @param[in] child The actor to move
   * @param[in] target The target actor
   * @return true if order has been modified
   */
  void LowerChildBelow(Actor& child, Actor& target) override;

  /**
   * @copydoc Dali::Internal::ActorParent::InsertChild()
   */
  void InsertChild(Actor& child, Actor& target, bool above) override;

  /**
   * @copydoc Dali::Actor::ChildAddedSignal()
   */
  Dali::Actor::ChildAddedSignalType& ChildAddedSignal()
  {
    return mChildAddedSignal;
  }

  /**
   * @copydoc Dali::Actor::ChildRemovedSignal()
   */
  Dali::Actor::ChildRemovedSignalType& ChildRemovedSignal()
  {
    return mChildRemovedSignal;
  }

  /**
   * @copydoc DevelActor::ChildOrderChangedSignal
   */
  DevelActor::ChildOrderChangedSignalType& ChildOrderChangedSignal()
  {
    return mChildOrderChangedSignal;
  }

  /**
   * Traverse the actor tree, inserting actors into the depth tree in render order.
   * @param[in] sceneGraphNodeDepths A vector capturing the nodes and their depth index
   * @param[in,out] depthIndex The current depth index (traversal index)
   * @note Children are visited in render order: ascending Property::DEPTH_INDEX, with ties
   *       broken by sibling order. mChildren itself is never reordered.
   */
  void DepthTraverseActorTree(OwnerPointer<SceneGraph::NodeDepths>& sceneGraphNodeDepths, int32_t& depthIndex);

  /**
   * @brief Whether any direct child has a non-default (non-zero) Property::DEPTH_INDEX.
   * @return true if at least one child overrides its render order.
   * @note When false, callers can iterate mChildren directly (render order == sibling order).
   */
  bool HasNonZeroDepthIndexChildren() const
  {
    return mChildrenWithNonZeroDepthIndex > 0u;
  }

  /**
   * @brief Get the children in render order (ascending Property::DEPTH_INDEX, ties broken by sibling order).
   * @details The result is cached and only recomputed when the render order actually changes
   *          (a child's DEPTH_INDEX changes, a child is added/removed, or siblings are reordered).
   *          mChildren is never modified. Only call this when HasNonZeroDepthIndexChildren() is true;
   *          otherwise render order equals sibling order and mChildren can be iterated directly.
   * @return A reference to the cached children in ascending render order. Valid until the
   *         next structural / order / DEPTH_INDEX change on this parent.
   */
  const ActorContainer& GetChildrenInDepthOrder();

  /**
   * @brief Maintain the non-zero DEPTH_INDEX child counter when a child's DEPTH_INDEX changes.
   * @param[in] oldDepthIndex The child's previous DEPTH_INDEX
   * @param[in] newDepthIndex The child's new DEPTH_INDEX
   */
  void NotifyChildDepthIndexChanged(int32_t oldDepthIndex, int32_t newDepthIndex)
  {
    if(oldDepthIndex == 0 && newDepthIndex != 0)
    {
      ++mChildrenWithNonZeroDepthIndex;
    }
    else if(oldDepthIndex != 0 && newDepthIndex == 0)
    {
      --mChildrenWithNonZeroDepthIndex;
    }
    // Any DEPTH_INDEX change (even between two non-zero values) alters render order.
    mRenderOrderCacheDirty = true;
  }

  /**
   * Helper to recursively connect a tree of actors.
   * This is not interrupted by user callbacks
   * @param[in]  depth The depth in the hierarchy of the actor
   * @param[in]  layer3DParentsCount The number of 3d layers in the hierarchy.
   * @param[out] connectionList On return, the list of connected actors which require notification.
   */
  void RecursiveConnectToScene(ActorContainer& connectionList, uint32_t layer3DParentsCount, uint32_t depth);

  /**
   * Helper to recursively disconnect a tree of actors.
   * This is not interrupted by user callbacks.
   * @param[out] disconnectionList On return, the list of disconnected actors which require notification.
   */
  void RecursiveDisconnectFromScene(ActorContainer& disconnectionList);

  /**
   * Helper to recursively change the number of 3d layers in a tree of actors.
   * This is not interrupted by user callbacks.
   * @param[in] layer3DParentsCountDiff Difference valaue of 3d layers count.
   */
  void RecursiveChangeLayer3dCount(int32_t layer3DParentsCountDiff);

  /**
   * @brief Propagates layout direction recursively.
   * @param[in] direction New layout direction.
   */
  void InheritLayoutDirectionRecursively(Dali::LayoutDirection::Type direction, bool set = false);

  /**
   * @brief Collects the actors whose language changed signal has not been notified of @p language.
   *
   * Visits this actor and its descendants, skipping descendants that have an explicit language together
   * with their subtrees. No callback is called during the traversal.
   * @param[in] table The language table
   * @param[in] language The effective language of this actor
   * @param[out] changedActors On return, the actors to notify, in depth-first pre-order
   */
  void CollectLanguageChanges(const ActorLanguageTable& table, ConstString language, ActorContainer& changedActors);

  /**
   * @brief Recursively emits the visibility-changed-signal on the actor tree.
   *
   * @param[in] visible The new visibility of the actor
   * @param[in] type Whether the actor's visible property has changed or a parent's
   */
  void EmitVisibilityChangedSignalRecursively(bool                 visible,
                                              VisibilityChangeType type);

  /**
   * @brief Propagates the actor's visibility on the actor tree, and retreives actor list to emit effective-visibility-changed-signal.
   *
   * @param[out] effectiveVisibilityActors On return, the list of actors whose effective visibility is changed.
   */
  void CollectEffectiveVisibilityActorsRecursively(ActorContainer& effectiveVisibilityActors);

  /**
   * @brief Propagates request of RenderTask reordering to its' children.
   * Once the reorder is requested to the RenderTaskList, the traversal is finished.
   */
  void RequestRenderTaskReorderRecursively();

private:
  ActorParentImpl(const ActorParentImpl&)            = delete; ///< Deleted copy constructor.
  ActorParentImpl& operator=(const ActorParentImpl&) = delete; ///< Deleted copy assignment operator.

  /**
   * @brief Adds a child Actor to this ActorParent, optionally at a specific sibling position.
   *
   * Shared implementation behind Add() and InsertChild(). When @p insertRelativeTo is null the
   * child is appended (topmost); otherwise it is inserted directly adjacent to that sibling so
   * that ChildAddedSignal is emitted only once, after the child is at its final position.
   * @param[in] child The child to add
   * @param[in] notify Emits notification if set to true
   * @param[in] insertRelativeTo The existing sibling to position the child next to, or null to append
   * @param[in] above If true, the child is placed immediately above @p insertRelativeTo; otherwise below
   */
  void AddChild(Actor& child, bool notify, Actor* insertRelativeTo, bool above);

  /**
   * @brief Emits the ChildAdded signal for this actor
   * @param[in] child The child actor that has been added
   */
  void EmitChildAddedSignal(Actor& child);

  /**
   * @brief Emits the ChildRemoved signal for this actor
   * @param[in] child The child actor that has been removed
   */
  void EmitChildRemovedSignal(Actor& child);

  /**
   * @brief Emit the child order changed signal, and rebuild the depth tree
   *
   * @param[in] child The child actor that changed order
   */
  void EmitOrderChangedAndRebuild(Actor& child);

private:
  Dali::Internal::Actor&                  mOwner; ///* Owning actor
  Dali::Actor::ChildAddedSignalType       mChildAddedSignal;
  Dali::Actor::ChildRemovedSignalType     mChildRemovedSignal;
  DevelActor::ChildOrderChangedSignalType mChildOrderChangedSignal;
  ActorContainer*                         mChildren{nullptr};                 ///< Container of referenced actors, lazily initialized
  ActorContainer*                         mRenderOrderCache{nullptr};         ///< Cached children in render order, lazily allocated only when DEPTH_INDEX is used
  uint32_t                                mChildrenWithNonZeroDepthIndex{0u}; ///< Count of children whose Property::DEPTH_INDEX != 0, for the render-order fast path
  bool                                    mRenderOrderCacheDirty{true};       ///< Whether mRenderOrderCache needs rebuilding
};

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif
