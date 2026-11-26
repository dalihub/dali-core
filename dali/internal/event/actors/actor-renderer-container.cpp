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
#include <dali/internal/event/actors/actor-impl.h>
#include <dali/internal/event/actors/actor-renderer-container.h>
#include <dali/internal/event/rendering/renderer-impl.h>
#include <dali/internal/update/manager/update-manager.h>

namespace DALI_NAMESPACE::Internal
{
RendererContainer::RendererContainer(EventThreadServices& eventThreadServices, bool isCache)
: EventThreadServicesHolder(eventThreadServices),
  mIsCache(isCache)
{
}

uint32_t RendererContainer::Add(const Actor& actor, Renderer& renderer, bool blending, Dali::BlendEquation::Type blendEquation)
{
  if(blending)
  {
    renderer.SetBlendEquation(blendEquation);
  }

  uint32_t index = 0u;

  // Duplication check
  auto end = mRenderers.end();
  for(auto iter = mRenderers.begin(); iter != end; ++iter, ++index)
  {
    if((*iter).Get() == &renderer)
    {
      return index;
    }
  }
  RendererPtr rendererPtr = RendererPtr(&renderer);
  mRenderers.push_back(rendererPtr);

  renderer.ActorAttached(actor);

  const auto& node = actor.GetNode();
  if(mIsCache)
  {
    AttachCacheRendererMessage(GetEventThreadServices().GetUpdateManager(), node, renderer.GetRendererSceneObject());
  }
  else
  {
    AttachRendererMessage(GetEventThreadServices().GetUpdateManager(), node, renderer.GetRendererSceneObject());
  }

  return index;
}

void RendererContainer::Remove(const Actor& actor, Renderer& renderer)
{
  const auto& node = actor.GetNode();

  auto end = mRenderers.end();
  for(auto iter = mRenderers.begin(); iter != end; ++iter)
  {
    if((*iter).Get() == &renderer)
    {
      renderer.ActorDetached(actor);

      mRenderers.erase(iter);

      if(mIsCache)
      {
        DetachCacheRendererMessage(GetEventThreadServices().GetUpdateManager(), node, renderer.GetRendererSceneObject());
      }
      else
      {
        DetachRendererMessage(GetEventThreadServices().GetUpdateManager(), node, renderer.GetRendererSceneObject());
      }
      break;
    }
  }
}

void RendererContainer::Remove(const Actor& actor, uint32_t index)
{
  if(index < mRenderers.size())
  {
    const auto& node = actor.GetNode();

    RendererPtr renderer = mRenderers[index];

    renderer->ActorDetached(actor);

    if(mIsCache)
    {
      DetachCacheRendererMessage(GetEventThreadServices().GetUpdateManager(), node, renderer->GetRendererSceneObject());
    }
    else
    {
      DetachRendererMessage(GetEventThreadServices().GetUpdateManager(), node, renderer->GetRendererSceneObject());
    }

    mRenderers.erase(mRenderers.begin() + index);
  }
}

void RendererContainer::RemoveAll(const Actor& actor)
{
  const auto& node = actor.GetNode();

  if(mIsCache)
  {
    for(auto&& renderer : mRenderers)
    {
      renderer->ActorDetached(actor);

      DetachCacheRendererMessage(GetEventThreadServices().GetUpdateManager(), node, renderer->GetRendererSceneObject());
    }
  }
  else
  {
    for(auto&& renderer : mRenderers)
    {
      renderer->ActorDetached(actor);

      DetachRendererMessage(GetEventThreadServices().GetUpdateManager(), node, renderer->GetRendererSceneObject());
    }
  }
  mRenderers.clear();
}

uint32_t RendererContainer::GetCount() const
{
  return static_cast<uint32_t>(mRenderers.size());
}

RendererPtr RendererContainer::GetRendererAt(uint32_t index) const
{
  return index < mRenderers.size() ? mRenderers[index] : nullptr;
}

void RendererContainer::SetBlending(Dali::BlendEquation::Type blendEquation)
{
  for(const auto& renderer : mRenderers)
  {
    renderer->SetBlendEquation(blendEquation);
  }
}

} //namespace DALI_NAMESPACE::Internal
