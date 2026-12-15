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
#include <dali/internal/event/render-tasks/render-task-list-impl.h>

// EXTERNAL INCLUDES
#include <algorithm>

// INTERNAL INCLUDES
#include <dali/integration-api/trace.h>
#include <dali/internal/event/actors/camera-actor-impl.h>
#include <dali/internal/event/actors/layer-impl.h>
#include <dali/internal/event/common/event-thread-services.h>
#include <dali/internal/event/render-tasks/render-task-defaults.h>
#include <dali/internal/event/render-tasks/render-task-impl.h>
#include <dali/internal/update/manager/update-manager.h>
#include <dali/internal/update/render-tasks/scene-graph-render-task-list.h>
#include <dali/internal/update/render-tasks/scene-graph-render-task.h>
#include <dali/public-api/common/dali-common.h>

using Dali::Internal::SceneGraph::UpdateManager;

#if defined(DEBUG_ENABLED)
namespace
{
Debug::Filter* gLogRenderList = Debug::Filter::New(Debug::Concise, false, "LOG_RENDER_TASK_LIST");
}
#endif

namespace DALI_NAMESPACE
{
namespace Internal
{
typedef std::vector<Actor*>                             OffScreenRenderableContainer;
typedef std::pair<Actor*, OffScreenRenderableContainer> ForwardOffScreenRenderableSubTree;
typedef std::vector<ForwardOffScreenRenderableSubTree>  OffScreenRenderableData;

namespace
{
static constexpr uint32_t ORDER_INDEX_OVERLAY_RENDER_TASK = INT32_MAX;
DALI_INIT_TRACE_FILTER(gTraceFilter, DALI_TRACE_PERFORMANCE_MARKER, false);

void EraseExclusiveTask(RenderTask* task, std::vector<RenderTask*>& tasks)
{
  auto position = std::find(tasks.begin(), tasks.end(), task);
  DALI_ASSERT_ALWAYS(position != tasks.end() && "Exclusive task is not registered in the source list");
  // Hit testing uses the first matching mapping task, so preserve survivor order.
  tasks.erase(position);
}

} //namespace

RenderTaskListPtr RenderTaskList::New(RenderTaskDefaults* defaults)
{
  RenderTaskListPtr taskList = new RenderTaskList(defaults);

  taskList->Initialize();

  return taskList;
}

RenderTaskPtr RenderTaskList::CreateTask()
{
  DALI_ASSERT_ALWAYS(mDefaults && "CreateTask() requires a RenderTaskDefaults provider");
  return CreateTask(&mDefaults->GetDefaultRootActor(), &mDefaults->GetDefaultCameraActor());
}

RenderTaskPtr RenderTaskList::CreateTask(Actor* sourceActor, CameraActor* cameraActor, bool isOverlayTask)
{
  RenderTaskPtr task = RenderTask::New(sourceActor, cameraActor, *this);
  mTasks.push_back(task);
  InvalidateMappingActorTasks();

  if(isOverlayTask)
  {
    task->SetOrderIndex(ORDER_INDEX_OVERLAY_RENDER_TASK);
  }

  // Setup mapping infomations between scenegraph rendertask
  this->MapNotifier(task->GetRenderTaskSceneObject(), *task);

  return task;
}

RenderTaskPtr RenderTaskList::CreateOverlayTask(Actor* sourceActor, CameraActor* cameraActor)
{
  if(!mOverlayRenderTask)
  {
    mOverlayRenderTask = CreateTask(sourceActor, cameraActor, true);
  }
  return mOverlayRenderTask;
}

void RenderTaskList::RemoveTask(Internal::RenderTask& task)
{
  for(RenderTaskContainer::iterator iter = mTasks.begin(); mTasks.end() != iter; ++iter)
  {
    RenderTask* ptr = iter->Get();

    if(ptr == &task)
    {
      if(mOverlayRenderTask == &task)
      {
        mOverlayRenderTask.Reset();
      }

      // Remove mapping infomations
      this->UnmapNotifier(task.GetRenderTaskSceneObject());

      // delete the task
      InvalidateMappingActorTasks();
      mTasks.erase(iter);

      task.RemoveRenderTaskSceneObject(*this);

      UpdateExclusiveRegistration(&task, false);
      break; // we're finished
    }
  }
}

uint32_t RenderTaskList::GetTaskCount() const
{
  return static_cast<uint32_t>(mTasks.size()); // only 4,294,967,295 render tasks supported
}

RenderTaskPtr RenderTaskList::GetTask(uint32_t index) const
{
  DALI_ASSERT_ALWAYS((index < mTasks.size()) && "RenderTask index out-of-range");

  return mTasks[index];
}

RenderTaskPtr RenderTaskList::GetOverlayTask() const
{
  RenderTaskPtr overlayRenderTask;
  if(mOverlayRenderTask)
  {
    overlayRenderTask = mOverlayRenderTask;
  }
  return overlayRenderTask;
}

const RenderTaskList::MappingActorTaskMap& RenderTaskList::GetMappingActorTasks() const
{
  if(mMappingActorTasksDirty)
  {
    {
      DALI_TRACE_SCOPE(gTraceFilter, "DALI_RENDER_TASK_LIST_COLLECT_MAPPING_ACTORS");
      for(auto iter = mTasks.rbegin(); iter != mTasks.rend(); ++iter)
      {
        RenderTask& task = *iter->Get();
        if(task.GetFrameBuffer())
        {
          Dali::Actor mappingActor = task.GetScreenToFrameBufferMappingActor();
          if(mappingActor)
          {
            const uint32_t mappingActorId      = mappingActor.GetProperty<int32_t>(Dali::Actor::Property::ID);
            mMappingActorTasks[mappingActorId] = &task;
          }
        }
      }
    }
    mMappingActorTasksDirty = false;
  }
  return mMappingActorTasks;
}

void RenderTaskList::InvalidateMappingActorTasks()
{
  mMappingActorTasksDirty = true;
  if(!mMappingActorTasks.empty())
  {
    decltype(mMappingActorTasks)().swap(mMappingActorTasks);
  }
}

void RenderTaskList::UpdateExclusiveRegistration(RenderTask* task, bool exclusive)
{
  auto found = mExclusiveTasks.find(task);
  if(!exclusive)
  {
    if(found != mExclusiveTasks.end())
    {
      RemoveExclusiveSource(task, found->second);
      mExclusiveTasks.erase(found);
    }
    return;
  }

  if(found == mExclusiveTasks.end())
  {
    found = mExclusiveTasks.try_emplace(task).first;
  }

  auto&  registration = found->second;
  Actor* source       = task->GetSourceActor();
  if(registration.source != source || registration.actor.GetActor() != source)
  {
    RemoveExclusiveSource(task, registration);
    registration.source = source;
    registration.actor.SetActor(source);
    if(source)
    {
      mExclusiveSources[source].tasks.push_back(task);
    }
  }
  const auto mappingActor  = task->GetScreenToFrameBufferMappingActor();
  const bool isMappingTask = source && mappingActor && &GetImplementation(mappingActor) == source;
  if(registration.isMappingTask != isMappingTask)
  {
    auto& mappingTasks = mExclusiveSources.at(source).mappingTasks;
    if(isMappingTask)
    {
      mappingTasks.push_back(task);
    }
    else
    {
      EraseExclusiveTask(task, mappingTasks);
    }
    registration.isMappingTask = isMappingTask;
  }
}

void RenderTaskList::RemoveExclusiveSource(RenderTask* task, ExclusiveRegistration& registration)
{
  auto found = mExclusiveSources.find(registration.source);
  if(found != mExclusiveSources.end())
  {
    auto& source = found->second;
    if(registration.isMappingTask)
    {
      EraseExclusiveTask(task, source.mappingTasks);
    }
    EraseExclusiveTask(task, source.tasks);
    if(source.tasks.empty())
    {
      mExclusiveSources.erase(found);
    }
  }
  registration.isMappingTask = false;
}

bool RenderTaskList::IsSourceActorOfExclusiveTask(const Actor& actor) const
{
  auto found = mExclusiveSources.find(&actor);
  if(found != mExclusiveSources.end())
  {
    for(auto* task : found->second.tasks)
    {
      if(mExclusiveTasks.at(task).actor.GetActor() == &actor)
      {
        return true;
      }
    }
  }
  return false;
}

RenderTaskPtr RenderTaskList::GetExclusiveMappingTask(const Actor& actor) const
{
  auto found = mExclusiveSources.find(&actor);
  if(found != mExclusiveSources.end())
  {
    for(auto* task : found->second.mappingTasks)
    {
      if(mExclusiveTasks.at(task).actor.GetActor() == &actor)
      {
        return RenderTaskPtr(task);
      }
    }
  }
  return nullptr;
}

void RenderTaskList::SortTasks()
{
  if(!mIsRequestedToSortTask)
  {
    return;
  }
  DALI_TRACE_SCOPE(gTraceFilter, "DALI_RENDER_TASK_LIST_SORT");

  std::stable_sort(mTasks.begin(), mTasks.end(), [](RenderTaskPtr first, RenderTaskPtr second) -> bool
  { return first->GetOrderIndex() < second->GetOrderIndex(); });
  InvalidateMappingActorTasks();

  OwnerPointer<std::vector<const SceneGraph::RenderTask*>> sortedTasks(new std::vector<const SceneGraph::RenderTask*>());
  for(auto&& task : mTasks)
  {
    sortedTasks->push_back(task->GetRenderTaskSceneObject());
  }
  SortTasksMessage(GetEventThreadServices(), *mSceneObject, sortedTasks);
  mIsRequestedToSortTask = false;
}

bool IsWithinSourceActors(const Actor& sourceActor, Actor& actor)
{
  bool   isInside     = false;
  Actor* currentActor = &actor;
  while(currentActor)
  {
    if(&sourceActor == currentActor)
    {
      isInside = true;
      break;
    }

    if(!!(currentActor->GetOffScreenRenderableType() & OffScreenRenderable::Type::FORWARD))
    {
      isInside = false;
      break;
    }
    currentActor = currentActor->GetParent();
  }
  return isInside;
}

void FindOffScreenRenderableWithinSubTree(Actor& rootActor, Actor& actor, uint32_t subTreeIndex, std::vector<Actor*>& onScreenSources, OffScreenRenderableData& renderableData, std::vector<bool>& traverseFinished)
{
  if(&actor != renderableData[subTreeIndex].first)
  {
    // New BACKWARD OffScreen Renderable
    if(!!(actor.GetOffScreenRenderableType() & OffScreenRenderable::Type::BACKWARD))
    {
      renderableData[subTreeIndex].second.push_back(&actor);
    }

    // New FORWARD OffScreen Renderable. It makes new subTree.
    if(!!(actor.GetOffScreenRenderableType() & OffScreenRenderable::Type::FORWARD))
    {
      ForwardOffScreenRenderableSubTree newSubTree;
      newSubTree.first = &actor;
      renderableData.push_back(newSubTree);
      traverseFinished.push_back(false);
      return;
    }

    // OnScreen Source and its child will be traversed by next loop.
    if(std::find(onScreenSources.begin(), onScreenSources.end(), &actor) != onScreenSources.end())
    {
      return;
    }

    if(rootActor.GetId() != actor.GetId() && actor.GetLayer().GetProperty<int32_t>(Dali::Actor::Property::ID) == static_cast<int32_t>(actor.GetId()))
    {
      return;
    }
  }

  uint32_t childCount = actor.GetChildCount();
  for(uint32_t i = 0; i < childCount; ++i)
  {
    auto child = actor.GetChildAt(i);
    FindOffScreenRenderableWithinSubTree(rootActor, *(child.Get()), subTreeIndex, onScreenSources, renderableData, traverseFinished);
  }
}

void RenderTaskList::ReorderTasks(Dali::Internal::LayerList& layerList)
{
  if(mIsRequestedToReorderTask)
  {
    std::vector<bool>       traverseFinished;
    OffScreenRenderableData renderableData;
    uint32_t                layerCount = layerList.GetLayerCount();
    uint32_t                taskCount  = GetTaskCount();
    std::vector<Actor*>     onScreenSources;
    for(uint32_t i = 0; i < taskCount; ++i)
    {
      auto renderTask = GetTask(i);
      if(!renderTask->GetFrameBuffer())
      {
        onScreenSources.push_back(renderTask->GetSourceActor());
      }
    }

    for(uint32_t i = 0; i < taskCount; ++i)
    {
      auto renderTask = GetTask(i);
      if(renderTask->GetFrameBuffer())
      {
        continue;
      }

      auto*                             sourceActor = renderTask->GetSourceActor();
      ForwardOffScreenRenderableSubTree subTree;
      subTree.first = sourceActor;
      renderableData.push_back(subTree);
      traverseFinished.push_back(false);

      uint32_t currentSubTreeIndex = 0;
      Actor*   root                = subTree.first;
      while(root)
      {
        Dali::Layer    sourceLayer      = root->GetLayer();
        const uint32_t sourceLayerDepth = sourceLayer.GetProperty<int32_t>(Dali::Layer::Property::DEPTH);
        for(uint32_t currentLayerIndex = 0; currentLayerIndex < layerCount; ++currentLayerIndex)
        {
          auto*                  layer     = layerList.GetLayer(currentLayerIndex);
          Dali::Internal::Actor* rootActor = nullptr;
          if(sourceLayerDepth == currentLayerIndex)
          {
            rootActor = root;
          }
          else
          {
            if(!IsWithinSourceActors(*root, *layer))
            {
              continue;
            }
            rootActor = layer;
          }
          FindOffScreenRenderableWithinSubTree(*rootActor, *rootActor, currentSubTreeIndex, onScreenSources, renderableData, traverseFinished);
        }

        traverseFinished[currentSubTreeIndex] = true;

        root = nullptr;
        for(currentSubTreeIndex = 0; currentSubTreeIndex < traverseFinished.size(); ++currentSubTreeIndex)
        {
          if(!traverseFinished[currentSubTreeIndex])
          {
            root = renderableData[currentSubTreeIndex].first;
            break;
          }
        }
      }
    }

    // Default Task should have the lowest OrderIndex number.
    int32_t  orderIndex   = GetTask(0u)->GetOrderIndex();
    uint32_t subTreeCount = static_cast<uint32_t>(renderableData.size());
    for(uint32_t i = subTreeCount - 1; i < subTreeCount; --i)
    {
      auto subTree = renderableData[i];
      for(auto&& actor : subTree.second)
      {
        Dali::Vector<Dali::RenderTask> tasks;
        actor->GetOffScreenRenderTasks(tasks, false);
        for(auto&& task : tasks)
        {
          GetImplementation(task).SetOrderIndex(orderIndex++);
        }
      }

      if(subTree.first && !!(subTree.first->GetOffScreenRenderableType() & OffScreenRenderable::Type::FORWARD))
      {
        Dali::Vector<Dali::RenderTask> tasks;
        subTree.first->GetOffScreenRenderTasks(tasks, true);
        for(auto&& task : tasks)
        {
          GetImplementation(task).SetOrderIndex(orderIndex++);
        }
      }
    }

    SortTasks();
  }
  mIsRequestedToReorderTask = false;
}

RenderTaskList::RenderTaskList(RenderTaskDefaults* defaults)
: EventThreadServicesHolder(EventThreadServices::Get()),
  mDefaults(defaults),
  mSceneObject(nullptr)
{
}

RenderTaskList::~RenderTaskList()
{
  if(DALI_UNLIKELY(!EventThreadServices::IsEventThread()))
  {
    DALI_LOG_ERROR("~RenderTaskList[%p] called from non-UI thread! something unknown issue will be happened!\n", this);
  }

  if(DALI_LIKELY(EventThreadServices::IsCoreRunning() && mSceneObject))
  {
    // Remove the render task list using a message to the update manager
    RemoveRenderTaskListMessage(GetEventThreadServices().GetUpdateManager(), *mSceneObject);
  }
}

void RenderTaskList::Initialize()
{
  // Create a new render task list, Keep a const pointer to the render task list.
  mSceneObject = SceneGraph::RenderTaskList::New();

  OwnerPointer<SceneGraph::RenderTaskList> transferOwnership(const_cast<SceneGraph::RenderTaskList*>(mSceneObject));
  AddRenderTaskListMessage(GetEventThreadServices().GetUpdateManager(), transferOwnership);

  // set the callback to call us back when tasks are completed
  mSceneObject->SetCompleteNotificationInterface(this);
}

void RenderTaskList::NotifyCompleted(CompleteNotificationInterface::ParameterList notifierIdList)
{
  DALI_LOG_TRACE_METHOD(gLogRenderList);

  RenderTaskContainer finishedRenderTasks;

  for(const auto& notifierId : notifierIdList)
  {
    auto* renderTask = GetEventObject(notifierId);
    if(DALI_LIKELY(renderTask))
    {
      // Check if this render task hold inputed scenegraph render task.
      DALI_ASSERT_DEBUG(renderTask->GetRenderTaskSceneObject()->GetNotifyId() == notifierId);

      if(renderTask->HasFinished())
      {
        finishedRenderTasks.push_back(renderTask);
      }
    }
  }

  // Now it's safe to emit the signals
  for(auto&& item : finishedRenderTasks)
  {
    item->EmitSignalFinish();
  }
}

void RenderTaskList::RecoverFromContextLoss()
{
  for(auto&& item : mTasks)
  {
    // If the render target renders only once to an offscreen, re-render the render task
    if(item->GetRefreshRate() == Dali::RenderTask::REFRESH_ONCE && item->GetFrameBuffer())
    {
      item->SetRefreshRate(Dali::RenderTask::REFRESH_ONCE);
    }
  }
}

const SceneGraph::RenderTaskList& RenderTaskList::GetSceneObject() const
{
  return *mSceneObject;
}

} // namespace Internal

} //namespace DALI_NAMESPACE
