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
 */

// CLASS HEADER
#include <dali/internal/event/actors/actor-parent.h>

// INTERNAL INCLUDES
#include <dali/devel-api/actors/layer-devel.h>
#include <dali/devel-api/common/vector-wrapper.h>
#include <dali/internal/event/actors/actor-impl.h>
#include <dali/internal/event/actors/actor-language-table.h>
#include <dali/internal/event/common/scene-impl.h>
#include <dali/internal/event/render-tasks/render-task-list-impl.h>
#include <dali/public-api/common/dali-utility.h>

// EXTERNAL INCLUDES
#include <algorithm>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace
{
/// Helper for emitting signals with multiple parameters
template<typename Signal, typename... Param>
void EmitSignal(Actor& actor, Signal& signal, Param... params)
{
  if(!signal.Empty())
  {
    Dali::Actor handle(&actor);
    signal.Emit(handle, params...);
  }
}

} // anonymous namespace

ActorParentImpl::ActorParentImpl(Actor& owner)
: mOwner(owner),
  mChildAddedSignal(),
  mChildRemovedSignal(),
  mChildOrderChangedSignal()
{
}

ActorParentImpl::~ActorParentImpl()
{
  delete mChildren;
  delete mRenderOrderCache;
}

void ActorParentImpl::Add(Actor& child, bool notify)
{
  AddChild(child, notify, nullptr, false);
}

void ActorParentImpl::AddChild(Actor& child, bool notify, Actor* insertRelativeTo, bool above)
{
  DALI_ASSERT_ALWAYS(&mOwner != &child && "Cannot add actor to itself");
  DALI_ASSERT_ALWAYS(!child.IsRoot() && "Cannot add root actor");

  if(!mChildren)
  {
    mChildren = new ActorContainer;
  }

  Actor* oldParent = child.GetParent();

  // child might already be ours
  if(&mOwner != oldParent)
  {
    // if we already have parent, unparent us first
    if(oldParent)
    {
      oldParent->Remove(child, notify); // This causes OnChildRemove callback & ChildRemoved signal

      // Old parent may need to readjust to missing child
      if(oldParent->RelayoutDependentOnChildren())
      {
        oldParent->RelayoutRequest();
      }
    }

    // Guard against Add() during previous OnChildRemove callback
    if(!child.GetParent())
    {
      // Do this first, since user callbacks from within SetParent() may need to remove child.
      // When an anchor is given, insert directly at the final position so the child is where it
      // belongs before any notification below; otherwise append (topmost).
      if(insertRelativeTo)
      {
        auto iter = std::find(mChildren->begin(), mChildren->end(), insertRelativeTo);
        if(iter != mChildren->end() && above)
        {
          ++iter; // insert directly after the anchor -> immediately above it
        }
        // If the anchor vanished (e.g. removed during the old parent's OnChildRemove), insert()
        // with end() falls back to appending.
        mChildren->insert(iter, ActorPtr(&child));
      }
      else
      {
        mChildren->push_back(ActorPtr(&child));
      }

      // Keep the render-order fast-path counter in sync with the child's DEPTH_INDEX.
      if(child.GetDepthIndex() != 0)
      {
        ++mChildrenWithNonZeroDepthIndex;
      }
      mRenderOrderCacheDirty = true;

      // SetParent asserts that child can be added
      child.SetParent(&mOwner, notify);

      if(notify)
      {
        // Notification for derived classes
        mOwner.OnChildAdd(child);
        EmitChildAddedSignal(child);
      }

      child.mParentImpl.InheritLayoutDirectionRecursively(mOwner.GetEffectiveLayoutDirection());

      // Only put in a relayout request if there is a suitable dependency
      if(mOwner.RelayoutDependentOnChildren())
      {
        mOwner.RelayoutRequest();
      }

      // Notify the language changes of the attached subtree once the attach is complete, so that callbacks
      // see the final parent, scene connection and layout direction. If a callback above moved the child,
      // that attach has notified it; if a callback removed it, removal is not notified. A child with its own
      // language is not visited, since the attach changes no effective language in its subtree.
      ActorLanguageTable* languageTable = ActorLanguageTable::Get();
      if(languageTable && languageTable->IsTraversalRequired() && child.GetParent() == &mOwner && !child.HasExplicitLanguage())
      {
        ActorContainer changedActors;
        child.mParentImpl.CollectLanguageChanges(*languageTable, languageTable->GetEffectiveLanguage(child), changedActors);
        languageTable->Emit(changedActors);
      }
    }
  }
}

void ActorParentImpl::Remove(Actor& child, bool notify)
{
  if((&mOwner == &child) || (!mChildren))
  {
    // no children or removing itself
    return;
  }

  ActorPtr removed;

  // Find the child in mChildren, and unparent it
  ActorIter end = mChildren->end();
  for(ActorIter iter = mChildren->begin(); iter != end; ++iter)
  {
    if((*iter).Get() == &child)
    {
      // Keep handle for OnChildRemove notification
      removed = (*iter);

      // Keep the render-order fast-path counter in sync with the child's DEPTH_INDEX.
      if(child.GetDepthIndex() != 0)
      {
        --mChildrenWithNonZeroDepthIndex;
      }
      mRenderOrderCacheDirty = true;

      // Do this first, since user callbacks from within SetParent() may need to add the child
      mChildren->erase(iter);

      DALI_ASSERT_DEBUG(removed->GetParent() == &mOwner);
      removed->SetParent(nullptr, notify);

      break;
    }
  }

  if(removed)
  {
    // Only put in a relayout request if there is a suitable dependency
    if(mOwner.RelayoutDependentOnChildren())
    {
      mOwner.RelayoutRequest();
    }
  }

  if(notify)
  {
    // Notification for derived classes
    mOwner.OnChildRemove(child);
    EmitChildRemovedSignal(child);
  }
}

void ActorParentImpl::RemoveAll()
{
  if(!mChildren || mChildren->empty())
  {
    // no children to remove
    return;
  }

  // Detach the whole container up front so that any re-entrant callback (OnChildRemove /
  // ChildRemoved) observes an already-empty parent and cannot disturb the sequence we iterate.
  // The local container keeps every child referenced until its notification has been sent.
  ActorContainer removedChildren;
  std::swap(removedChildren, *mChildren);

  // All children are leaving, so reset the render-order fast-path bookkeeping in one shot.
  mChildrenWithNonZeroDepthIndex = 0u;
  mRenderOrderCacheDirty         = true;

  for(auto& childPtr : removedChildren)
  {
    Actor& child = *childPtr;
    DALI_ASSERT_DEBUG(child.GetParent() == &mOwner);
    child.SetParent(nullptr); // This causes scene-graph disconnection & related notifications

    // Notification for derived classes and applications, mirroring Remove().
    mOwner.OnChildRemove(child);
    EmitChildRemovedSignal(child);
  }

  // Only put in a relayout request if there is a suitable dependency
  if(mOwner.RelayoutDependentOnChildren())
  {
    mOwner.RelayoutRequest();
  }
}

uint32_t ActorParentImpl::GetChildCount() const
{
  return (nullptr != mChildren) ? static_cast<uint32_t>(mChildren->size()) : 0; // only 4,294,967,295 children per actor
}

ActorPtr ActorParentImpl::GetChildAt(uint32_t index) const
{
  DALI_ASSERT_ALWAYS(index < GetChildCount());

  return ((mChildren) ? (*mChildren)[index] : ActorPtr());
}

ActorPtr ActorParentImpl::FindChildByName(const std::string_view& actorName)
{
  ActorPtr child = nullptr;
  if(actorName == mOwner.GetName())
  {
    child = &mOwner;
  }
  else if(mChildren)
  {
    for(const auto& actor : *mChildren)
    {
      child = actor->FindChildByName(actorName);

      if(child)
      {
        break;
      }
    }
  }
  return child;
}

ActorPtr ActorParentImpl::FindChildById(const uint32_t id)
{
  ActorPtr child = nullptr;
  if(id == mOwner.GetId())
  {
    child = &mOwner;
  }
  else if(mChildren)
  {
    for(const auto& actor : *mChildren)
    {
      child = actor->FindChildById(id);

      if(child)
      {
        break;
      }
    }
  }
  return child;
}

void ActorParentImpl::UnparentChildren()
{
  if(mChildren)
  {
    for(const auto& child : *mChildren)
    {
      child->SetParent(nullptr);
    }
  }
}

void ActorParentImpl::SetSiblingOrderOfChild(
  Actor&   child,
  uint32_t order)
{
  if(mChildren && !mChildren->empty())
  {
    uint32_t currentOrder = GetSiblingOrderOfChild(child);
    if(order != currentOrder)
    {
      if(order == 0)
      {
        LowerChildToBottom(child);
      }
      else if(order < mChildren->size() - 1)
      {
        if(order > currentOrder)
        {
          RaiseChildAbove(child, *((*mChildren)[order]));
        }
        else
        {
          LowerChildBelow(child, *((*mChildren)[order]));
        }
      }
      else
      {
        RaiseChildToTop(child);
      }
    }
  }
}

uint32_t ActorParentImpl::GetSiblingOrderOfChild(const Actor& child) const
{
  uint32_t order = 0;
  if(mChildren && !mChildren->empty())
  {
    for(std::size_t i = 0; i < mChildren->size(); ++i)
    {
      if((*mChildren)[i] == &child)
      {
        order = static_cast<uint32_t>(i);
        break;
      }
    }
  }
  return order;
}

void ActorParentImpl::RaiseChild(Actor& child)
{
  bool changed = false;
  if(mChildren && !mChildren->empty() && mChildren->back() != &child) // If not already at end
  {
    for(std::size_t i = 0; i + 1 < mChildren->size(); ++i)
    {
      if((*mChildren)[i] == &child)
      {
        // Swap with next
        ActorPtr next       = std::move((*mChildren)[i + 1]);
        (*mChildren)[i + 1] = &child;
        (*mChildren)[i]     = std::move(next);
        changed             = true;
        break;
      }
    }
  }
  if(changed)
  {
    RequestRenderTaskReorderRecursively();
    EmitOrderChangedAndRebuild(child);
  }
}

void ActorParentImpl::LowerChild(Actor& child)
{
  bool changed = false;
  if(mChildren && !mChildren->empty() && mChildren->front() != &child) // If not already at beginning
  {
    for(std::size_t i = 1; i < mChildren->size(); ++i)
    {
      if((*mChildren)[i] == &child)
      {
        // Swap with previous
        ActorPtr previous   = std::move((*mChildren)[i - 1]);
        (*mChildren)[i - 1] = &child;
        (*mChildren)[i]     = std::move(previous);
        changed             = true;
        break;
      }
    }
  }
  if(changed)
  {
    RequestRenderTaskReorderRecursively();
    EmitOrderChangedAndRebuild(child);
  }
}

void ActorParentImpl::RaiseChildToTop(Actor& child)
{
  bool changed = false;
  if(mChildren && !mChildren->empty() && mChildren->back() != &child) // If not already at end
  {
    auto iter = std::find(mChildren->begin(), mChildren->end(), &child);
    if(iter != mChildren->end())
    {
      ActorPtr childPtr(&child); // ensure actor remains referenced.

      mChildren->erase(iter);
      mChildren->push_back(childPtr);
      changed = true;
    }
  }
  if(changed)
  {
    RequestRenderTaskReorderRecursively();
    EmitOrderChangedAndRebuild(child);
  }
}

void ActorParentImpl::LowerChildToBottom(Actor& child)
{
  bool changed = false;
  if(mChildren && !mChildren->empty() && mChildren->front() != &child) // If not already at bottom,
  {
    auto iter = std::find(mChildren->begin(), mChildren->end(), &child);
    if(iter != mChildren->end())
    {
      ActorPtr childPtr(&child); // ensure actor remains referenced.

      mChildren->erase(iter);
      mChildren->insert(mChildren->begin(), childPtr);
      changed = true;
    }
  }
  if(changed)
  {
    RequestRenderTaskReorderRecursively();
    EmitOrderChangedAndRebuild(child);
  }
}

void ActorParentImpl::RaiseChildAbove(Actor& child, Actor& target)
{
  bool raised = false;
  if(mChildren && !mChildren->empty() && mChildren->back() != &child && target.GetParent() == child.GetParent()) // If not already at top
  {
    auto targetIter = std::find(mChildren->begin(), mChildren->end(), &target);
    auto childIter  = std::find(mChildren->begin(), mChildren->end(), &child);
    if(childIter < targetIter)
    {
      ActorPtr childPtr(&child); // ensure actor actor remains referenced.

      mChildren->erase(childIter);
      // Erasing early invalidates the targetIter. (Conversely, inserting first may also
      // invalidate actorIter)
      targetIter = std::find(mChildren->begin(), mChildren->end(), &target);
      ++targetIter;
      mChildren->insert(targetIter, childPtr);
    }
    raised = true;
  }
  if(raised)
  {
    RequestRenderTaskReorderRecursively();
    EmitOrderChangedAndRebuild(child);
  }
}

void ActorParentImpl::LowerChildBelow(Actor& child, Actor& target)
{
  bool lowered = false;

  // If not already at bottom
  if(mChildren && !mChildren->empty() && mChildren->front() != &child && target.GetParent() == child.GetParent())
  {
    auto targetIter = std::find(mChildren->begin(), mChildren->end(), &target);
    auto childIter  = std::find(mChildren->begin(), mChildren->end(), &child);

    if(childIter > targetIter)
    {
      ActorPtr childPtr(&child); // ensure actor actor remains referenced.

      mChildren->erase(childIter); // actor only invalidates iterators at or after actor point.
      mChildren->insert(targetIter, childPtr);
    }
    lowered = true;
  }
  if(lowered)
  {
    RequestRenderTaskReorderRecursively();
    EmitOrderChangedAndRebuild(child);
  }
}

void ActorParentImpl::InsertChild(Actor& child, Actor& target, bool above)
{
  DALI_ASSERT_ALWAYS(&child != &target && "Cannot insert actor relative to itself");

  // The target must already be one of our children for the relative position to be meaningful.
  if(target.GetParent() != &mOwner)
  {
    DALI_LOG_WARNING("Target Actor must be a child of this actor, insertion not done.\n");
    return;
  }

  if(child.GetParent() != &mOwner)
  {
    // Fresh insertion (new child or reparented from elsewhere): add it directly at the final
    // position. This reparents from any old parent (with ChildRemoved), connects to the scene,
    // and emits ChildAddedSignal exactly once, after the child is where it belongs - never at an
    // intermediate top-of-list position. No ChildOrderChanged: the child had no previous order.
    AddChild(child, true, &target, above);
    return;
  }

  // Pure sibling reorder: the child is already ours, so move it adjacent to the target and
  // report it as an order change (no re-add).
  auto childIter = std::find(mChildren->begin(), mChildren->end(), &child);
  if(childIter == mChildren->end())
  {
    return;
  }

  ActorPtr childPtr(&child); // ensure the actor remains referenced across erase/insert.
  mChildren->erase(childIter);

  // Erasing invalidates iterators, so locate the target afterwards.
  auto targetIter = std::find(mChildren->begin(), mChildren->end(), &target);
  if(above)
  {
    ++targetIter; // insert directly after the target -> immediately above it
  }
  mChildren->insert(targetIter, childPtr);

  RequestRenderTaskReorderRecursively();
  EmitOrderChangedAndRebuild(child);
}

void ActorParentImpl::DepthTraverseActorTree(OwnerPointer<SceneGraph::NodeDepths>& sceneGraphNodeDepths,
                                             int32_t&                              depthIndex)
{
  uint32_t sortedDepth = depthIndex * DevelLayer::SIBLING_ORDER_MULTIPLIER;
  mOwner.SetSortingDepth(sortedDepth);
  sceneGraphNodeDepths->Add(const_cast<SceneGraph::Node*>(&mOwner.GetNode()), sortedDepth);

  // Create/add to children of this node
  if(mChildren)
  {
    // Visit children in render order (ascending DEPTH_INDEX, ties broken by sibling order).
    // When no child overrides its DEPTH_INDEX, render order == sibling order, so we take the
    // fast path over mChildren directly without copying/sorting. mChildren is never modified.
    const ActorContainer& orderedChildren = HasNonZeroDepthIndexChildren() ? GetChildrenInDepthOrder() : *mChildren;

    if(mOwner.GetChildrenDepthIndexPolicy() == DevelActor::ChildrenDepthIndexPolicy::INCREASE)
    {
      for(const auto& child : orderedChildren)
      {
        ++depthIndex;
        child->mParentImpl.DepthTraverseActorTree(sceneGraphNodeDepths, depthIndex);
      }
    }
    else
    {
      int32_t       maxDepthIndex   = depthIndex;
      const int32_t childDepthIndex = ++depthIndex;
      for(const auto& child : orderedChildren)
      {
        depthIndex = childDepthIndex;
        child->mParentImpl.DepthTraverseActorTree(sceneGraphNodeDepths, depthIndex);
        maxDepthIndex = Max(maxDepthIndex, depthIndex);
      }
      depthIndex = maxDepthIndex;
    }
  }
}

const ActorContainer& ActorParentImpl::GetChildrenInDepthOrder()
{
  if(!mRenderOrderCache)
  {
    mRenderOrderCache = new ActorContainer();
  }

  // The cache is rebuilt only when the render order actually changed (DEPTH_INDEX,
  // add/remove or sibling reorder). In steady state this is a cheap read.
  if(mRenderOrderCacheDirty)
  {
    ActorContainer& cache = *mRenderOrderCache;
    if(mChildren)
    {
      cache = *mChildren; // copy the sibling-ordered list, then reorder by DEPTH_INDEX

      // Stable sort keeps sibling order for children sharing the same DEPTH_INDEX.
      std::stable_sort(cache.begin(), cache.end(), [](const ActorPtr& lhs, const ActorPtr& rhs)
      { return lhs->GetDepthIndex() < rhs->GetDepthIndex(); });
    }
    else
    {
      cache.clear();
    }
    mRenderOrderCacheDirty = false;
  }

  return *mRenderOrderCache;
}

void ActorParentImpl::RecursiveConnectToScene(ActorContainer& connectionList, uint32_t layer3DParentsCount, uint32_t depth)
{
  DALI_ASSERT_ALWAYS(!mOwner.OnScene());

  if(mOwner.mIsLayer)
  {
    if(static_cast<Dali::Internal::Layer*>(&mOwner)->GetBehavior() == Dali::Layer::Behavior::LAYER_3D)
    {
      // This is 3d layer. Propagate it to all children.
      ++layer3DParentsCount;
    }
  }

  mOwner.mIsOnScene           = true;
  mOwner.mDepth               = static_cast<uint16_t>(depth);               // overflow ignored, not expected in practice
  mOwner.mLayer3DParentsCount = static_cast<uint16_t>(layer3DParentsCount); // overflow ignored, not expected in practice
  mOwner.ConnectToSceneGraph();

  mOwner.RequestRenderTaskReorder();

  // Notification for internal derived classes
  mOwner.OnSceneConnectionInternal();

  // This stage is atomic; avoid emitting callbacks until all Actors are connected
  connectionList.push_back(ActorPtr(&mOwner));

  if(mOwner.mScene && mOwner.IsOverlay())
  {
    mOwner.mScene->SetOverlayContent();
  }

  // Recursively connect children
  if(mChildren)
  {
    for(const auto& actor : *mChildren)
    {
      actor->SetScene(*mOwner.mScene);
      actor->mParentImpl.RecursiveConnectToScene(connectionList, layer3DParentsCount, depth + 1);
    }
  }
}

void ActorParentImpl::RecursiveDisconnectFromScene(ActorContainer& disconnectionList)
{
  if(mOwner.mScene && mOwner.IsOverlay())
  {
    mOwner.mScene->RemoveOverlayContent();
  }

  // need to change state first so that internals relying on IsOnScene() inside OnSceneDisconnectionInternal() get the correct value
  mOwner.mIsOnScene           = false;
  mOwner.mScene               = nullptr;
  mOwner.mLayer3DParentsCount = 0;

  // Recursively disconnect children
  if(mChildren)
  {
    for(const auto& actor : *mChildren)
    {
      actor->mParentImpl.RecursiveDisconnectFromScene(disconnectionList);
    }
  }

  // This stage is atomic; avoid emitting callbacks until all Actors are disconnected
  disconnectionList.push_back(ActorPtr(&mOwner));

  // Notification for internal derived classes
  mOwner.OnSceneDisconnectionInternal();
  mOwner.DisconnectFromSceneGraph();
}

void ActorParentImpl::RecursiveChangeLayer3dCount(int32_t layer3DParentsCountDiff)
{
  mOwner.mLayer3DParentsCount += layer3DParentsCountDiff; // overflow ignored, not expected in practice

  // Recursively change the value
  if(mChildren)
  {
    for(const auto& actor : *mChildren)
    {
      actor->mParentImpl.RecursiveChangeLayer3dCount(layer3DParentsCountDiff);
    }
  }
}

void ActorParentImpl::InheritLayoutDirectionRecursively(Dali::LayoutDirection::Type direction, bool set)
{
  if(mOwner.mInheritLayoutDirection || set)
  {
    if(mOwner.mLayoutDirection != direction)
    {
      mOwner.mLayoutDirection = direction;
      mOwner.EmitLayoutDirectionChangedSignal(direction);
      mOwner.RelayoutRequest();
    }

    if(mChildren)
    {
      for(const auto& child : *mChildren)
      {
        child->mParentImpl.InheritLayoutDirectionRecursively(direction);
      }
    }
  }
}

void ActorParentImpl::CollectLanguageChanges(const ActorLanguageTable& table, ConstString language, ActorContainer& changedActors)
{
  if(mOwner.HasLanguageSignal() && table.GetLastNotifiedLanguage(mOwner) != language)
  {
    changedActors.push_back(ActorPtr(&mOwner));
  }

  if(mChildren)
  {
    for(const auto& child : *mChildren)
    {
      // A child with its own language keeps its effective language, and so does its subtree.
      if(!child->HasExplicitLanguage())
      {
        child->mParentImpl.CollectLanguageChanges(table, language, changedActors);
      }
    }
  }
}

void ActorParentImpl::EmitVisibilityChangedSignalRecursively(
  bool                 visible,
  VisibilityChangeType type)
{
  if(!visible && mOwner.OnScene())
  {
    // The actor should receive an interrupted event when it is hidden.
    mOwner.GetScene().SendInterruptedEvents(&mOwner);
  }

  mOwner.EmitVisibilityChangedSignal(visible, type);

  if(mChildren)
  {
    for(const auto& child : *mChildren)
    {
      child->mParentImpl.EmitVisibilityChangedSignalRecursively(visible, VisibilityChangeType::PARENT);
    }
  }
}

void ActorParentImpl::CollectEffectiveVisibilityActorsRecursively(ActorContainer& effectiveVisibilityActors)
{
  effectiveVisibilityActors.push_back(ActorPtr(&mOwner));

  if(mChildren)
  {
    for(const auto& child : *mChildren)
    {
      if(child->GetProperty(Dali::Actor::Property::VISIBLE).Get<bool>())
      {
        child->mParentImpl.CollectEffectiveVisibilityActorsRecursively(effectiveVisibilityActors);
      }
    }
  }
}

void ActorParentImpl::RequestRenderTaskReorderRecursively()
{
  if(mOwner.OnScene() && mOwner.GetScene().GetRenderTaskList().IsReorderRequested())
  {
    return;
  }

  mOwner.RequestRenderTaskReorder();

  if(mChildren)
  {
    for(const auto& child : *mChildren)
    {
      child->mParentImpl.RequestRenderTaskReorderRecursively();
    }
  }
}

void ActorParentImpl::EmitChildAddedSignal(Actor& child)
{
  EmitSignal(mOwner, mChildAddedSignal, Dali::Actor(&child));
}

void ActorParentImpl::EmitChildRemovedSignal(Actor& child)
{
  EmitSignal(mOwner, mChildRemovedSignal, Dali::Actor(&child));
}

void ActorParentImpl::EmitOrderChangedAndRebuild(Actor& child)
{
  // A sibling reorder changes the tie-break between children of equal DEPTH_INDEX.
  mRenderOrderCacheDirty = true;

  EmitSignal(mOwner, mChildOrderChangedSignal, Dali::Actor(&child));

  if(mOwner.OnScene())
  {
    mOwner.GetScene().RequestRebuildDepthTree();
  }
}

} // namespace Internal

} //namespace DALI_NAMESPACE
